#pragma once

#include "ColonySim/DevEvents.h"
#include "ColonySim/MountCalls.h"
#include "ColonySim/Api.h"
#include "ColonySim/Allies.h"
#include "ColonySim/Assault.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Doors.h"
#include "ColonySim/HitStop.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/FastTravel.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Random.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/MechMoves.h"
#include "ColonySim/ShieldBelt.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Newcomers.h"
#include "ColonySim/Travellers.h"
#include "ColonySim/DangerMap.h"
#include "ColonySim/ThreatMap.h"
#include "ColonySim/World.h"
#include "ColonySim/WorkMotions.h"

#include <limits>
#include <cstdint>
#include <map>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class ClusterSystem;
struct Fighter;

class TerrainDress;
class Procgen;
struct TerrainRules;
class AnimalSystem;
class WildlifeSystem;
enum class PlantSprout : uint8_t;
class Breeding;
class Fire;
class Gas;
class Flood;
class ApparelSystem;
class Construction;
struct CityGround;
struct ShipDeck;
class Def;
struct Quest;
struct Site;
class DefDatabase;
class ArtillerySystem;
class DefenseSystem;
class DrugSystem;
class Filth;
class BaseWear;
class Grime;
class Floors;
class RoomStats;
struct Colonist;
struct PawnLooks;
struct TalkStaging;
struct PawnGenes;
struct GeneEffects;
class Designations;
class ExplosiveSystem;
class FighterSystem;
struct FighterMachine;
class Areas;
class DepartmentSystem;
class JobTitles;
class StockKeeper;
struct DepartmentCommand;
class Wires;
class Husbandry;
class InspirationSystem;
class MentalBreakSystem;
class NatureEvents;
class JobSystem;
class Lights;
class Windows;
class MeleeSystem;
class FallRule;
class ParkourSystem;
class ToppleSystem;
class CoverTaker;
class Executions;
class PawnCarrier;
class DeepResources;
class Mineables;
class MovementSystem;
class WoundViews;
class MoodSystem;
class MedicineSystem;
class SurgerySystem;
class RecreationSystem;
class SocialSystem;
class AttendantSystem;
class ResearchSystem;
class ResonanceSystem;
class PatchSystem;
class TalentSystem;
class TraitBook;
class TravelSystem;
class OuterLand;
class TrainSystem;
struct TrainSeat;
struct RailLayout;
struct HighwayLayout;
class OutlandSystem;
class NeedsSystem;
class RaidSystem;
class PlayerParty;
class SquadSystem;
struct PartyCommand;
struct PartyMember;
struct PartyPerson;
class CommanderSystem;
class FieldCare;
class HauntSystem;
class RiftSystem;
class MonsterSystem;
class LairSystem;
class MoundSystem;
class Plants;
class PowerGrid;
class Regions;
class PrisonerSystem;
class TradeSystem;
class TownBrain;
class TownChildren;
class CaptiveSystem;
struct HeldPawn;
struct MotionView;
class TownLife;
class EggLaying;
struct Town;
struct TownLost;
class ArenaSystem;
class CityDamage;
class CityLife;
class LandingSystem;
class AirTraffic;
class StarPortSystem;
class OilSystem;
class BoatSystem;
class FishingSystem;
struct FishHaul;
struct WaterOrderCommand;
class PoolSystem;
class Burials;
class GatheringSystem;
class Facilities;
class BinderSystem;
class SpecialWork;
class AircraftSystem;
class RidingSystem;
class ThrowSystem;
class FlungSystem;
class AbilitySystem;
class SpellSystem;
class LevitateSystem;
class DreadSystem;
class CycloneSystem;
class VolcanoSystem;
class GravitySystem;
class PortalSystem;
class SurgeSystem;
class WaveSystem;
class MeteorSystem;
class AbilityTuning;
class MartialSystem;
class PushSystem;
class Spares;
class FrostSystem;
class BlizzardSystem;
class FrostNovaSystem;
class RootSystem;
class Economy;
class ConvoySystem;
class RoadTraffic;
struct RoadRun;
struct ConvoyView;
class FlightSystem;
class GazeSystem;
class WallRunSystem;
class AirdropSystem;
class GlideSystem;
class GlideWay;
class WorkFlights;
class NestSystem;
class CustomsSystem;
class CallerSystem;
class QuestSystem;
struct StoryChiefState;
struct StoryCityState;
struct CityPose;
struct CrowdPlace;
struct StoryVillage;
class ShipSystem;
class StarshipSystem;
struct Aircraft;
struct StarshipView;
class CaravanSystem;
class TransportPodSystem;
struct PodCommand;
struct PodFlight;
class Rooms;
class Roads;
class TemperatureSystem;
class SpoilageSystem;
class LootSystem;
class CraftingSystem;
class RepairSystem;
class Things;
class UpperFloors;
class RoofCollapse;
class PitchedRoofs;
class GlassHouses;
class Weather;
class Zones;
class Farming;
class LetterSystem;
class NarratorSystem;
class DisasterSystem;
struct Snapshot;
struct ThingView;
struct OtherMapView;
class SimSaveAccess;
class StateHasher;
struct Visit;

// The planet the game is on (docs/design/world-map.md). Off (the default), there is no world: the map is
// made from SimSettings::seed in the temperate forest, as before W2. On, the sim makes the world from
// these settings and the colony's map is the start tile's: its biome, climate and map seed.
struct WorldSettings {
    bool enabled = false;
    uint64_t seed = 0;   // 0: the sim's seed
    int width = 0;       // tiles; 0 takes the WorldGen def's
    int height = 0;
    // How the world is made (World::kNoiseGenerator, kPlanetGenerator). 0: the newest, then stored here, so an older
    // game keeps the world it began on.
    int generator = 0;
    // The colony's tile. -1: picked when the sim is made, by the scenario's biome, and then stored
    // here, so a save or replay always names the tile.
    int startTile = -1;
    // This sim is another map (W5, docs/design/other-maps.md): `startTile` is the visited tile, which may
    // hold a settlement, and the colony's own tile is not here.
    bool visit = false;
    // One connected world (trial, docs/design/joined-world.md): the other tiles' maps are cut out of the land round the
    // colony's, made as somebody walks up to them, and walked onto with no loading. Off: a map is only reached by a trip.
    bool joined = false;
};

// Sizes a world can have (0 takes the def's) and a start tile that is a tile or -1. Saves and replays
// refuse other settings.
inline bool worldSettingsValid(const WorldSettings& w) {
    return w.width >= 0 && w.width <= 1000 && w.height >= 0 && w.height <= 500 && w.startTile >= -1 && w.generator >= 0 && w.generator <= World::kHomeGenerator &&
           (w.startTile < 0 || w.width == 0 || w.height == 0 || w.startTile < w.width * w.height);
}

struct SimSettings {
    uint64_t seed = 0;
    int mapSize = 512;  // cells per side
    int pawns = 0;      // Hauling test: pawns start at a stockpile zone in the middle
    int items = 0;      // and haul items scattered over the reachable map to it
    bool flatMap = false;               // all soil at height 0, for tests
    std::string pawnDef = "Human";      // Things defs the hauling test spawns
    std::string haulItemDef = "Steel";
    // Record a state hash every this many game seconds (0: never), for replays to compare.
    int64_t checkpointEvery = kSecondsPerHour;
    int pathBudget = Pathfinder::kDefaultBudget;  // path search work per step (docs/design/pathfinding.md)
    // A Scenarios def to start (e.g. "Crashlanded"): colonists made from the seed, with starting
    // items, near the middle of the map (docs/design/colonists.md). Empty: no scenario.
    std::string scenario{};
    // A TownLayouts def to stamp a town of (towns plan, the Debug page's town scene): built after the scenario, east of
    // the map's middle, for TownRules `debugFaction`. Empty: no town.
    std::string town{};
    // Wild animals when the map is made (docs/design/animal-life.md): 0 for none, else the biome's
    // animal density in percent (100 = as the biome says). Needs the Biomes and animal defs.
    int wildAnimals = 0;
    WorldSettings world{};  // saved in its own section, "world"
    // The game second the sim starts at (another map made in play starts at the colony's time). Not
    // saved: a save has the time it reached.
    int64_t startSecond = 0;
    // Real minutes a game day lasts at 1x, kBaseDayMinutes (48) to kMaxDayMinutes (120): the
    // new-game option. Walking, fighting and work keep their real-time speed; the calendar slows
    // (docs/design/day-length.md). SetDayLengthCommand changes it in play; the save keeps the
    // current one in its "clock" section.
    int dayMinutes = kBaseDayMinutes;
    // A sea coast forced on the map (tools and tests only, not saved): the way to the sea in degrees (0 = east,
    // 90 = north) and the share of the map under sea; NaN / 0 leave it to the world tile (docs/design/coast-farms.md).
    float coastDeg = std::numeric_limits<float>::quiet_NaN();
    float coastShare = 0.0f;
    // The great insect lair under the colony's own map (docs/design/insect-lair.md). Saved in its own section, "lair"; off
    // in tools and tests that don't ask for it. `lairAt`: the bottom of its hole; out of bounds, a place is looked for.
    bool insectLair = false;
    // A volcano stands in the middle of the map (docs/design/volcano.md): the volcano's own tile, and test scenes.
    bool volcano = false;
    CellPos lairAt{-1, -1, 0};
    // A joined tile's map (docs/design/joined-world.md): the colony's land it is cut out of, and where its corner lies on
    // that, in metres from the colony's corner. Set by the colony's sim, not saved (the tile says it).
    const OuterLand* land = nullptr;
    int landX = 0;
    int landY = 0;
    float landZ = 0.0f;    // the land's height that this map calls 0
    bool ruins = true;                  // false: no generated ruins and none of their loot, for tests that count things
};

struct SimStats {
    uint64_t hauls = 0;
    uint64_t failedJobs = 0;
    uint64_t repaths = 0;  // paths asked for again because a pawn gave up on its walk
};

// The state hash after a step, recorded every SimSettings::checkpointEvery game seconds.
// Time standing still (abilities.md "Time stop"). Saved.
struct TimeStopState {
    Entity caster = kNoEntity;  // the last one for whom it stood still
    bool asked = false;         // it stops when this step is over
    int age = 0;                // steps it has stood
    int life = 0;               // and will stand, 0 when it runs
    std::string ability;
    float x = 0.0f, y = 0.0f, z = 0.0f;  // where it went out from
    int level = 0;
};

struct Checkpoint {
    int64_t step = 0;  // Sim::time().ran() (the game second with the 48-minute day)
    uint64_t hash = 0;
};

// Wall time spent in each system of a step, summed over the steps run while it is set on a Sim
// (`simrun --perf`, docs/design/sim-cost.md). Names are string literals.
struct StepProfile {
    std::vector<const char*> names;
    std::vector<double> ms;
    int64_t steps = 0;
    void add(const char* name, double elapsedMs) {
        for (size_t i = 0; i < names.size(); ++i) {
            if (names[i] == name) {
                ms[i] += elapsedMs;
                return;
            }
        }
        names.push_back(name);
        ms.push_back(elapsedMs);
    }
};

class Sim;

// Another world tile's map (W5, docs/design/other-maps.md): a sim of its own, made the first time a
// caravan visits the tile and kept from then on, stepped with the colony's.
// A trip by a flying machine to another world tile (docs/design/outland.md step 3): it flies off its map, then is off
// every map for `seconds`, then comes in over the tile's map and lands; those inside get out there.
inline constexpr int kStarshipOrbit = -2;  // ShuttleTrip::to of the starship on its way up
struct ShuttleCargo {
    std::string item;  // Things defName
    int count = 0;
};
struct ShuttleTrip {
    int stage = 0;              // 0 flying off the map it left, 1 between maps, 2 coming in to land, 3 in orbit (the starship)
    int fromMap = -1;           // the tile of the map it left (-1: the colony's)
    int atMap = -1;             // stage 2: the tile of the map it lands on (-1: the colony's)
    int to = -1;                // the world tile it flies to
    uint32_t aircraft = 0;      // stage 0: its id on the map it left; stage 2: on the map it lands on
    std::string def;            // its def by name
    float hp = 0.0f;
    std::vector<Entity> pawns;  // inside, off the map (stage 0 not yet the rider, who is still at the controls)
    float wayX = 0.0f;          // the way from the map it left towards `to`, on the map
    float wayY = 0.0f;
    float padX = 0.0f;          // stage 2: where it lands
    float padY = 0.0f;
    double progress = 0.0;      // stage 1: game seconds flown
    double seconds = 0.0;
    std::vector<ShuttleCargo> cargo;  // a boat's hold
    float fuel = -1.0f;               // and its tank; below 0 full
};

// God mode for testing (sneed 2026-12-14, docs/design/god-mode.md, GodModeCommand): whether it is on, the colony's own
// research from before it came on (put back when it goes off), and the weapons it gave (taken away then).
// On a weapon god mode gave (GodModeState::gifts): ids get reused, so only a thing with this is taken back.
struct GodGift {
    uint8_t set = 1;
};
struct GodModeState {
    bool on = false;
    std::string researchCurrent;
    std::vector<std::string> researchDone;           // sorted
    std::map<std::string, double> researchProgress;
    std::vector<Entity> gifts;
    static constexpr int kBuildSteps = 150;          // a plan builds itself in this many steps: 5 real seconds at 1x
};

// Developer options for looking round the world (docs/design/dev-travel.md, GodModeCommand). Kept by the colony's sim and
// handed to every other map's.
struct DevMap {
    int tile = -1;
    int64_t leftAt = -1;  // the step the main pawn left it by dev travel; -1 while it is there
};
struct DevOptions {
    bool safe = false;   // the main pawn can't be hurt
    bool peace = false;  // nobody turns hostile
    int homeX = -1;      // the cell of the colony's map the main pawn left from, to come back to; -1 none
    int homeY = -1;
    std::vector<DevMap> maps;  // maps made only by dev travel: dropped a while after it leaves
    static constexpr int kDropSteps = 300;  // 10 real seconds at 1x: long after Unreal has switched to the next map
    bool any() const { return safe || peace || homeX >= 0 || !maps.empty(); }
};

struct OtherMap {
    int tile = -1;
    int64_t madeAt = 0;  // the colony's game second when it was made
    std::unique_ptr<Sim> sim;
};

struct TownPlan;  // TownGen.h
struct JoinedPending;  // JoinedWorld.h
struct JoinedWorldRules;
struct JoinedPacking;

// A joined tile's map with nobody of the player's near (docs/design/joined-world.md): kept as its save, not run. The time
// that passed is made up for when somebody comes back.
struct SleepingMap {
    int tile = -1;
    int64_t madeAt = 0;
    int64_t seconds = 0;  // the game second it went to sleep
    uint64_t hash = 0;    // its state then
    std::vector<uint8_t> save;
};

// An enemy that went over a tile's edge after one of the player's people (docs/design/joined-world.md).
struct JoinedChase {
    int tile = -1;           // the map it is on now
    Entity pawn = kNoEntity;
    int from = -1;           // where it came from
    int64_t until = 0;       // game second it gives up, unless it sees somebody again
    bool back = false;       // on its way home
};

// What the joined world did, for tools and tests; not state.
struct JoinedStats {
    int made = 0;          // maps made on a worker thread
    int woken = 0;
    int slept = 0;
    int dropped = 0;       // tiles nobody had changed: not kept, the seed makes them again
    int crossings = 0;
    int chasers = 0;       // of them, enemies after somebody
    int shotsOver = 0;     // shots that flew on into the next tile
    int waits = 0;         // times the game had to wait for a map that was not ready
    double waitMs = 0.0;
    double joinMs = 0.0;   // the longest a finished map took to be let in, on the game's thread
    double crossMs = 0.0;  // the longest crossing
    double sleepMs = 0.0;  // the longest putting to sleep
    double workMs = 0.0;   // the last map's time on the worker thread
};

// The whole game state and its rules. Unreal sends commands, reads events and snapshots, and
// never changes sim state directly (docs/design/bridge.md).
class COLONY_API Sim {
public:
    // A sim with no defs: a map but no things. Enough for terrain work and the Stage 0 tests.
    explicit Sim(const SimSettings& settings);
    // Things are made from `defs`, which every sim made from it shares. The hauling test needs the
    // Things defs it names and the WorkTypes def Hauling.
    Sim(const SimSettings& settings, std::shared_ptr<const DefDatabase> defs);
    ~Sim();
    Sim(const Sim&) = delete;
    Sim& operator=(const Sim&) = delete;

    // Advances one game second: applies the commands submitted since the last step, in order,
    // then runs every system.
    void step();
    void stepMany(int64_t steps);
    // Before the first step only (the new-game character screen, docs/design/new-game.md): applies the commands
    // submitted so far without running anything else or moving the clock, so the player can reroll and edit the
    // starting colonists while the game waits. They are logged at step 0, so a replay applies them in its first step
    // before anything runs, with the same result. False (and nothing applied) once the game has stepped.
    bool applyPregameCommands();
    // Times each system of the following steps into `profile` (null: off, the default). Not saved,
    // not hashed.
    void setProfile(StepProfile* profile) { profile_ = profile; }

    // Queues a command for the start of the next step. Returns its id: 1, 2, 3... in submit
    // order, which a CommandFailed event names.
    uint64_t submit(Command command);
    // Every command applied so far, failed ones included.
    const std::vector<LoggedCommand>& commandLog() const { return commandLog_; }

    // What happened during the last step (before the first step: while setting up the map).
    // Cleared when the next step starts, so read it after every step.
    const std::vector<Event>& events() const { return events_; }

    // Fills `out` with what Unreal draws, reusing its memory.
    void writeSnapshot(Snapshot& out) const;
    // Only the quests and the story: they are the colony's, also while another map is the one looked at.
    void writeQuests(Snapshot& out) const;
    void personaHears();  // tells the ship's persona what happened this step
    int homeCount(const std::string& what) const;  // "Crops", "Bedrooms", "Storage", "People" (QuestSystem::HomeCounter)
    int mainLevel() const;                         // the main character's, wherever they are; 1 when there is none
    // One thing at a time (sneed 2026-12-23, docs/design/narrator.md). `why` gets it in plain words.
    bool homeAttacked() const;                            // enemies are on the colony's map
    bool homeFought() const;                              // monsters, a mad pack, insects or machines that no raid brought are after the colony
    bool underWay(std::string* why = nullptr) const;      // either, or the main character is away, or a quest is being done
    bool gatheringHolds(std::string* why = nullptr) const;  // people sit at a feast or a wedding (Gatherings.h)
    bool homeBusy(std::string* why = nullptr) const;      // or an event has only just begun: whoever wants to send a raid waits
    bool eventsHeld(std::string* why = nullptr) const;    // under way, or a quest's raid is about to come: no chance events
    bool placesWait() const { return home_ != nullptr ? home_->homeAttacked() : homeAttacked(); }
    bool mainAway() const;
    int homeTile() const;  // the colony's world tile; -1 in a game without a world
    // Where an accepted quest is done; false when it has no place of its own (or is done with it). Is anybody of the colony there?
    bool questPlace(const Quest& quest, int& tile, float& x, float& y, float& radius) const;
    bool atQuestPlace(const Quest& quest) const;
    bool questHolds(const Quest& quest) const;
    void stepQuestPlaces();
    bool startQuest(uint32_t id, std::string& error);
    bool canStart(const Quest& quest, std::string& why) const;
    // The story's word on what is open yet (talents, things to use), on the colony's own map or on another one of its.
    void shareStory(const Sim& home);
    // The story's village and its chief (docs/design/story.md "A village that comes up").
    int makeVillage(const StoryVillage& village, int minHops, int maxHops);
    void settleVillage(const StoryVillage& village);  // on this map's world and every other map's
    bool atVillage(int tile) const;                   // somebody of the colony is up and about on that tile's map
    StoryChiefState chiefOf(const StoryVillage& village);
    // The story in the big city (StoryCity.cpp, docs/design/story.md "In the city").
    int storyCityTile(const std::string& scene) const;
    StoryCityState storyCity(const std::string& goal, const std::string& who, const std::string& scene);
    bool storySilver(int count, bool really);
    int storySilverBrought() const;
    void stepStoryCity();
    std::string cityFaction() const;  // whose people live on this map's town; empty for none
    std::string companyWarning(int tile) const;  // before she goes to that tile with others; empty: nothing to say
    void companyTold();  // she has been told, and goes all the same
    bool storyPlace(const std::string& key, CrowdPlace& out) const;
    Entity storyPerson(const std::string& key) const;
    bool storyUsable(const QuestSystem& story, Entity pawn, Entity thing, std::string& label, std::string& error) const;
    bool storyTalk(const std::string& scene, const std::string& who);  // a talk scene with one of them, where they are
    bool storyUse(const QuestSystem& story, Entity pawn, Entity thing, std::string& error);
    bool storyPose(Entity pawn, CityPose& out) const;
    // The Count's mission in the chapter's second half (`mission` of its def, StoryMission.cpp, docs/design/story.md "The mission").
    void stepStoryMission();
    void stepMissionStep(const Quest& quest, const Def& def);  // what the step under way needs: guards, car, rescuers, pursuers
    void stepMissionForce(const Quest& quest, const Def& def, bool over);  // where they all go
    void stepMissionPrisoner(const Quest& quest, const Def& def);
    void stepMissionBring(const Quest& quest, const Def& def);
    void storyCastPlace(const Def& def, size_t cast);      // a place of this map's for somebody who stands in a pre-made building, or at the kerb
    bool storyPresetCell(const std::string& preset, int x, int y, int level, CellPos& out);  // blueprint coordinates to a cell
    bool storyKerb(const std::string& key, CellPos& out);  // where a car pulls up for the room of that person of the cast
    bool storyBind(Entity by, Entity who);                 // ties, searches and strips them; their clothes go into `by`'s bag
    uint32_t storyCarBeside(Entity carrier) const;         // the car that would take the prisoner on the back; 0 for none
    bool storySeat(Entity carrier, std::string& error);    // who is on the back goes into the car beside; false: no car, or why not
    bool storySpotAway(CellPos from, float least, float most, uint64_t seed, CellPos& out);  // a way off, with room for a car
    Entity missionPrisoner(const Def& def, Sim*& where);   // wherever they are now
    bool chiefMissing(const std::string& faction) const;
    bool headToTake(const QuestSystem& story, Entity thing) const;
    bool enemyNear(Entity pawn, float metres, bool sameFloor = false) const;
    bool startScene(uint32_t quest, std::string& error);
    bool startTalkHere(const std::string& scene, Entity player, std::vector<Entity> with, Event& told, std::string& error, bool evenAlone = false);  // SimTalk.cpp
    bool talkHolds(Entity pawn) const;             // it waits while the player walks up to talk with it
    void shareThreat(const Sim& home);             // another map of the colony's: threats there follow the colony's level and settings
    // The remnant seraph's magnetic field (def block `magField`, docs/design/monsters.md "Seraph"): up for `onSeconds`,
    // down for `offSeconds`, in a cycle set by the step count and the pawn, while it lives. Stateless, so nothing to save.
    bool magFieldUp(Entity pawn) const;

    // Hash of the whole game state: same seed and commands, same hash. Every piece of sim state
    // must go in it (docs/design/bridge.md). Costs about a microsecond per thing.
    uint64_t stateHash() const;
    const std::vector<Checkpoint>& checkpoints() const { return checkpoints_; }

    // A newcomer made like the scenario's colonists (Scenario.cpp); kNoEntity if it can't be placed. The sim's own (quests,
    // refugees) and dev set-ups' (simrun's crowds); a game's player gets people through commands and events.
    Entity joinColonist(CellPos cell, uint64_t seed);

    const SimSettings& settings() const { return settings_; }
    const DefDatabase& defs() const { return *defs_; }
    const GameTime& time() const { return time_; }
    int dayMinutes() const { return time_.dayMinutes; }
    // Sets the day length now (SetDayLengthCommand does this between steps; tests may call it
    // before the first step). Clamped to 48 to 120.
    void setDayMinutes(int minutes);
    const TerrainDress& terrainDress() const;
    // The caves, ruins and forest the map generators made, and their cosmetic pieces (docs/design/procgen.md). Null when
    // this map has none.
    const Procgen* procgen() const { return procgen_.get(); }
    PlantSprout sproutAllowed(CellPos c) const;
    void refreshTerrainDress();  // sim thread, after direct editMap() changes outside a step
    const Map& map() const { return map_; }
    // For tests and dev tools that change map-wide rules (Map::setWallClimb).
    Map& mapRules() { return map_; }
    // For map generation and tests that set the world up; the game changes the map through commands.
    Map& editMap() { return map_; }
    // Regions and reachability (docs/design/regions.md). Queries may rebuild, so not const.
    Regions& regions() { return map_.regions(); }
    // Cover from the eight sides and line of sight (docs/design/cover.md).
    Cover& cover() { return map_.cover(); }
    // The threat map of a faction, made empty the first time it is asked for.
    ThreatMap& threatMap(FactionId faction);
    uint64_t seed() const { return settings_.seed; }

    // Every pawn, item and building (docs/design/things.md).
    Things& things() { return *things_; }
    const Things& things() const { return *things_; }
    // Body parts, injuries, bleeding, downed and death (docs/design/health.md). Damage comes in
    // through `health().applyDamage` from other sim systems, or the DamagePawnCommand.
    HealthSystem& health() { return *health_; }
    const HealthSystem& health() const { return *health_; }
    // Food and rest (docs/design/needs.md). Eating and sleeping are jobs, see jobs().
    NeedsSystem& needs() { return *needs_; }
    const NeedsSystem& needs() const { return *needs_; }
    // Mood and thoughts (docs/design/mood.md).
    MoodSystem& mood() { return *mood_; }
    const MoodSystem& mood() const { return *mood_; }
    // Recreation, comfort and the outdoors need (docs/design/recreation.md).
    RecreationSystem& recreation() { return *recreation_; }
    const RecreationSystem& recreation() const { return *recreation_; }
    // Drugs, tolerance, addiction, withdrawal and drug policies (docs/design/drugs.md).
    DrugSystem& drugs() { return *drugs_; }
    const DrugSystem& drugs() const { return *drugs_; }
    // Research projects and what they unlock (docs/design/research.md).
    ResearchSystem& research() { return *research_; }
    const ResearchSystem& research() const { return *research_; }
    // Medicine: tend quality, medical care settings (docs/design/medicine.md).
    MedicineSystem& medicine() { return *medicine_; }
    const MedicineSystem& medicine() const { return *medicine_; }
    // Surgery: operations planned on patients, their success chances (docs/design/surgery.md).
    SurgerySystem& surgery() { return *surgery_; }
    const SurgerySystem& surgery() const { return *surgery_; }
    // The protagonist's talent XP, points and ranks (docs/design/talents.md).
    TalentSystem& talents() { return *talents_; }
    const TalentSystem& talents() const { return *talents_; }
    // Guns, projectiles, hitboxes and armor (docs/design/combat.md).
    CombatSystem& combat() { return *combat_; }
    const CombatSystem& combat() const { return *combat_; }
    // Ammo (docs/design/launcher-ammo.md, SimAmmo.cpp): whether an item is a crate of shells or rockets or a grenade, and
    // how many of them the pawn has room for on its launchers or its belt. EquipCommand takes them.
    bool isAmmo(DefId item) const;
    int ammoRoom(Entity pawn, DefId item) const;
    // Grenades: belts, throwing, fuses (docs/design/explosives.md). Blasts are `combat().explode`.
    ExplosiveSystem& explosives() { return *explosives_; }
    const ExplosiveSystem& explosives() const { return *explosives_; }
    // Turrets and traps (docs/design/defense.md).
    DefenseSystem& defense() { return *defense_; }
    const DefenseSystem& defense() const { return *defense_; }
    ArtillerySystem& artillery() { return *artillery_; }
    const ArtillerySystem& artillery() const { return *artillery_; }
    // Clothes and armor, outfits, stripping (docs/design/apparel.md).
    ApparelSystem& apparel() { return *apparel_; }
    const ApparelSystem& apparel() const { return *apparel_; }
    // What a health panel shows for a pawn; false if it has no body.
    bool healthReport(Entity pawn, HealthReport& out) const { return health_->report(pawn, out); }

    // The colonist the player controls directly (ControlPawnCommand), or kNoEntity.
    Entity controlledPawn() const;
    // Begins a talk (a Scenes def with `talk`, docs/design/scenes.md "Talks") between the player's character and `with`, in the order
    // of the def's people after the first: everybody is put where they can be seen, face to face, and EventType::StoryScene tells Unreal. Fails,
    // and moves nobody, when the player's character or one of them is in no state for it, too far off, or enemies are close.
    bool startTalk(const std::string& scene, const std::vector<Entity>& with, std::string& error);
    // The talk that was begun last, for whoever films it. Not saved: nothing in the game depends on it.
    const TalkStaging& talkStaging() const;
    // A protagonist made like the scenario's own (Scenario.cpp) at or near `cell`, for a scene that starts without one
    // (the Debug battle's player); kNoEntity if it can't be placed.
    Entity addProtagonist(CellPos cell, uint64_t seed);
    // A pawn's colonist record (name, skills...), or null if it is not a colonist.
    const Colonist* colonistOf(Entity pawn) const;
    // The player's colonists in slot order (by entity index), as RerollColonist and EditColonist count them.
    std::vector<Entity> startingColonistSlots() const;
    // The scenario's trait-point pool (its `traitPoints`), or -1 when its people have backstories.
    int scenarioTraitPoints() const;
    // The kill feed (docs/design/kill-feed.md). A PawnDied event's `target` is the killer: whoever last hurt the pawn with
    // a bullet, blow or blast within kKillCreditSteps, unless it died of something else (hunger, cold, illness...).
    // Which colour a name shows in, seen from the player: friendly (the colony, its tame animals), enemy (raiders,
    // other hostile sides, an animal on the attack) or neutral (wild animals, visitors, prisoners).
    static constexpr int64_t kKillCreditSteps = 3600;  // a game hour of real-time steps: long enough to bleed out
    enum class KillSide : uint8_t { Friendly, Enemy, Neutral };
    KillSide killSideOf(Entity pawn) const;
    // The short name a feed line shows: a person's nickname or first name, a tame animal's name, else its kind ("Deer").
    std::string feedName(Entity pawn) const;
    // What a talent move does at once (docs/design/talents.md): mending, and throwing down the enemies round her.
    void talentMoveEffect(Entity pawn, float heal, float radius, int knockSteps);
    // Names the killer on every PawnDied event of this step that has none. Runs at the end of every step; tests call it.
    void creditKills();
    // How a humanlike pawn looks (docs/design/looks.md), or null for other things.
    const PawnLooks* looksOf(Entity pawn) const;
    // A humanlike pawn's genes, made from its lineage (docs/design/genes.md), or null for other things.
    const PawnGenes* genesOf(Entity pawn) const;
    // sneed's races (docs/design/races.md): the pawn's debuff factor (1 without genes), whether it
    // stands under open sky with the sun up, the lineage a joiner or raider rolls from its seed, and
    // a nocturnal lineage's turned-round schedule.
    float geneDebuff(Entity pawn) const;
    bool sunlit(Entity pawn, const GeneEffects& fx) const;
    std::string joinerLineage(uint64_t seed) const;
    void giveNocturnalSchedule(Entity pawn);

    // The plant layer: wild plants from map generation, growing hourly (docs/design/plants.md).
    Plants& plants() { return *plants_; }
    const Plants& plants() const { return *plants_; }

    // The world map, or null when SimSettings::world is off (docs/design/world-map.md). It does not
    // change in play: made from its settings when the sim is made and again when a save loads.
    const World* world() const { return world_.get(); }
    // The land past the map's edge (docs/design/outland.md): null on maps under 192 m and flat maps.
    const OuterLand* outerLand() const { return outerLand_.get(); }
    const OutlandSystem& outland() const { return *outland_; }
    // What the world says about the colony's tile (biome, hills, river, road, climate, map seed),
    // or null without a world. The map generator (S8) and other maps (W5) read it.
    const WorldSite* site() const { return site_ ? &*site_ : nullptr; }
    // The biome the plants, animals and weather use: the start tile's, or the temperate forest.
    const std::string& biome() const { return biome_; }

    // Seasons, outdoor temperature, weather and snow (docs/design/weather.md).
    Weather& weather() { return *weather_; }
    const Weather& weather() const { return *weather_; }

    // The rock and ore layer, mined down by jobs (docs/design/mining.md), and the marks the player
    // has put on rock and plants for colonists to work on.
    Mineables& mineables() { return *mineables_; }
    const Mineables& mineables() const { return *mineables_; }
    // Deep deposits, the scanner and the deep drill (docs/design/deep-mining.md).
    DeepResources& deepResources() { return *deepResources_; }
    const DeepResources& deepResources() const { return *deepResources_; }
    Designations& designations() { return *designations_; }
    const Designations& designations() const { return *designations_; }

    // Problems setting up the start (e.g. a def the settings name is missing). Empty when fine.
    const std::vector<std::string>& setupErrors() const { return setupErrors_; }

    // Rooms, roofs and roles (docs/design/rooms.md). Brought up to date at the end of every step.
    Rooms& rooms() { return *rooms_; }
    const Rooms& rooms() const { return *rooms_; }

    // Light and darkness (docs/design/light.md). Brought up to date at the end of every step.
    Farming& farming() { return *farming_; }
    const Farming& farming() const { return *farming_; }
    Lights& lights() { return *lights_; }
    const Lights& lights() const { return *lights_; }
    Windows& windows() { return *windows_; }
    const Windows& windows() const { return *windows_; }
    // Floors, filth, room stats and the beauty need (docs/design/room-stats.md).
    Floors& floors() { return *floors_; }
    const Floors& floors() const { return *floors_; }
    Filth& filth() { return *filth_; }
    const Filth& filth() const { return *filth_; }
    // Built city roads and pavements (docs/design/roads.md, RoadCommand).
    // Hanging power wires (docs/design/power-wires.md, WireCommand).
    Wires& wires() { return *wires_; }
    const Wires& wires() const { return *wires_; }
    Roads& roads() { return *roads_; }
    const Roads& roads() const { return *roads_; }
    // How the base's walls, floors, roofs and paths have aged; looks only (docs/design/base-wear.md).
    BaseWear& baseWear() { return *baseWear_; }
    const BaseWear& baseWear() const { return *baseWear_; }
    Grime& grime() { return *grime_; }
    const Grime& grime() const { return *grime_; }
    RoomStats& roomStats() { return *roomStats_; }
    const RoomStats& roomStats() const { return *roomStats_; }

    // Room temperature, comfort and exposure (docs/design/temperature.md).
    TemperatureSystem& temperature() { return *temperature_; }
    const TemperatureSystem& temperature() const { return *temperature_; }
    SpoilageSystem& spoilage() { return *spoilage_; }
    const SpoilageSystem& spoilage() const { return *spoilage_; }
    // Quality, stuff and bench speed of what work tables make (docs/design/crafting.md).
    CraftingSystem& crafting() { return *crafting_; }
    const CraftingSystem& crafting() const { return *crafting_; }
    // Repair of clothes, armor and weapons, and upgrade parts on guns (docs/design/repair.md).
    RepairSystem& repair() { return *repair_; }
    const RepairSystem& repair() const { return *repair_; }
    // The temperature in the open right now, in degrees Celsius: the biome's season, the hour of the
    // day and the random drift (Weather::temperatureAt).
    float outdoorTemperature() const;
    // The open air's temperature at any game second, ignoring the override (for tests and previews).
    float outdoorTemperatureAt(int64_t gameSeconds) const;
    // A warm coat and hat on a pawn that just arrived, if it would freeze here in the next two days without.
    void dressForCold(Entity pawn);
    // The temperature under rock: the biome's mean over the year.
    float groundTemperature() const;
    // Fixes the outdoor temperature (and so the ground's) for tests and `simrun --outdoor`. Not saved:
    // a loaded game goes back to the biome's own. Pass nullopt to let the biome decide again.
    void setOutdoorOverride(std::optional<float> celsius);

    // Upper floors and the rules for laying them (docs/design/levels.md).
    UpperFloors& upperFloors() { return *upperFloors_; }
    const UpperFloors& upperFloors() const { return *upperFloors_; }
    // Allowed areas: named cell sets a pawn can be limited to (docs/design/areas.md).
    // The square round the map's middle that people on foot take work in (docs/design/areas.md): its reach each way in
    // metres, 0 for the whole map. False (with why) for one out of bounds.
    bool setWorkSquare(int half, std::string& why);
    int workSquareLeast() const;
    Areas& areas() { return *areas_; }
    const Areas& areas() const { return *areas_; }
    // Departments and stock orders (docs/design/departments.md): a colony of hundreds.
    const DepartmentSystem& departments() const { return *departments_; }
    const StockKeeper& stock() const { return *stock_; }
    // "farmer", "builder"... beside a name, from the work the person does most (docs/design/job-titles.md).
    const JobTitles& jobTitles() const { return *jobTitles_; }
    PitchedRoofs& pitchedRoofs() { return *pitchedRoofs_; }
    const PitchedRoofs& pitchedRoofs() const { return *pitchedRoofs_; }
    // Glass houses (docs/design/glass-houses.md).
    GlassHouses& glassHouses() { return *glassHouses_; }
    const GlassHouses& glassHouses() const { return *glassHouses_; }
    RoofCollapse& roofCollapse() { return *roofCollapse_; }
    const RoofCollapse& roofCollapse() const { return *roofCollapse_; }

    // Stockpile zones (docs/design/jobs.md).
    const Zones& zones() const { return *zones_; }
    // Work types, the think list, jobs and reservations (docs/design/jobs.md).
    JobSystem& jobs() { return *jobs_; }
    const JobSystem& jobs() const { return *jobs_; }

    // Drafted colonists and other factions' pawns: where to stand, whom to shoot (docs/design/fighters.md).
    FighterSystem& fighters() { return *fighters_; }
    const FighterSystem& fighters() const { return *fighters_; }
    // Melee swings, blocks and dodges (docs/design/melee.md).
    MeleeSystem& melee() { return *melee_; }
    const MeleeSystem& melee() const { return *melee_; }
    // Vaults, climbs onto tops, drops and roll landings (docs/design/parkour.md).
    ParkourSystem& parkour() { return *parkour_; }
    const ParkourSystem& parkour() const { return *parkour_; }
    // How badly a fall hurts (docs/design/falls.md).
    FallRule& falls() { return *falls_; }
    const FallRule& falls() const { return *falls_; }
    ToppleSystem& topple() { return *topple_; }  // knock-overs (docs/design/solids.md)
    const ToppleSystem& topple() const { return *topple_; }
    CoverTaker& coverTaker() { return *coverTaker_; }
    const CoverTaker& coverTaker() const { return *coverTaker_; }
    Executions& executions() { return *executions_; }
    const Executions& executions() const { return *executions_; }
    PawnCarrier& pawnCarrier() { return *pawnCarrier_; }
    const PawnCarrier& pawnCarrier() const { return *pawnCarrier_; }

    // Opinions, interactions, bonds and social fights (docs/design/social.md).
    SocialSystem& social() { return *social_; }
    const SocialSystem& social() const { return *social_; }
    // The concubine role and its work (docs/design/concubines.md).
    AttendantSystem& attendants() { return *attendants_; }
    const AttendantSystem& attendants() const { return *attendants_; }

    // Wild animals: herds, grazing, sleep, coming and going at the edges (docs/design/animal-life.md).
    AnimalSystem& animals() { return *animals_; }
    const AnimalSystem& animals() const { return *animals_; }
    // The wild animals of the country round the colony, as numbers (docs/design/wildlife.md).
    WildlifeSystem& wildlife() { return *wildlife_; }
    const WildlifeSystem& wildlife() const { return *wildlife_; }
    // Raids, raid squads and the colony alarm with its defense roles (docs/design/raids.md).
    RaidSystem& raids() { return *raids_; }
    const RaidSystem& raids() const { return *raids_; }
    // The RTS command layer: squads, control groups, formations and squad goals (docs/design/squads.md).
    // Those who go along with the player's character (docs/design/party.md). This map's part of it; party() is the one list of
    // everybody in it on every map, the hurt and the dead too, asked of the colony's sim.
    PlayerParty& playerParty() { return *party_; }
    const PlayerParty& playerParty() const { return *party_; }
    std::vector<PartyPerson> party() const;
    SquadSystem& squads() { return *squads_; }
    const SquadSystem& squads() const { return *squads_; }
    CommanderSystem& commander() { return *commander_; }
    const CommanderSystem& commander() const { return *commander_; }
    AllySystem& allies() { return *allies_; }
    const AllySystem& allies() const { return *allies_; }
    // The goods the towns send each other, met on this map (docs/design/convoys.md).
    ConvoySystem& convoys() { return *convoys_; }
    const ConvoySystem& convoys() const { return *convoys_; }
    RoadTraffic& roadTraffic() { return *traffic_; }
    const RoadTraffic& roadTraffic() const { return *traffic_; }
    // Medics, firefighters and rescue under fire (F10, docs/design/field-care.md).
    FieldCare& fieldCare() { return *fieldCare_; }
    const FieldCare& fieldCare() const { return *fieldCare_; }

    // Brood mounds and Remnant clusters (docs/design/monsters.md).
    MonsterSystem& monsters() { return *monsters_; }
    HauntSystem& haunts() { return *haunts_; }
    RiftSystem& rifts() { return *rifts_; }
    const RiftSystem& rifts() const { return *rifts_; }
    MoundSystem& mounds() { return *mounds_; }
    LairSystem& lair() { return *lair_; }
    const LairSystem& lair() const { return *lair_; }

    // The narrator, incidents and threat points (docs/design/narrator.md).
    NatureEvents& nature() { return *nature_; }
    const NatureEvents& nature() const { return *nature_; }
    NewcomerSystem& newcomers() { return *newcomers_; }
    const NewcomerSystem& newcomers() const { return *newcomers_; }
    NarratorSystem& narrator() { return *narrator_; }
    const NarratorSystem& narrator() const { return *narrator_; }
    // Loot tables: what raiders drop, cargo pods, ancient stashes (docs/design/loot.md).
    LootSystem& loot() { return *loot_; }
    const LootSystem& loot() const { return *loot_; }
    // Disasters and bad events: solar flare, toxic fallout, volcanic winter, flashstorm, psychic waves, blight,
    // manhunters, short circuits (docs/design/disasters.md).
    DisasterSystem& disasters() { return *disasters_; }
    const DisasterSystem& disasters() const { return *disasters_; }
    // Prisoners: capture, feeding, warden talks, recruiting and release (docs/design/prisoners.md).
    // The spaceship ending: parts, reactor, siege waves, launch (docs/design/ship.md).
    ShipSystem& ship() { return *ship_; }
    const ShipSystem& ship() const { return *ship_; }
    StarshipSystem& starship() { return *starship_; }
    const StarshipSystem& starship() const { return *starship_; }
    void writeStarship(StarshipView& view) const;  // for a snapshot of another map
    uint64_t starshipVolleys() const { return starshipVolleys_; }  // steps its guns fired in (tests, smoke)
    // Caravans on the world map (docs/design/caravans.md); they need a world.
    CaravanSystem& caravans() { return *caravans_; }
    const CaravanSystem& caravans() const { return *caravans_; }
    // Transport pods: loading, launching and flights (docs/design/transport-pods.md).
    TransportPodSystem& pods() { return *pods_; }
    const TransportPodSystem& pods() const { return *pods_; }
    PrisonerSystem& prisoners() { return *prisoners_; }
    const PrisonerSystem& prisoners() const { return *prisoners_; }
    // Quests: offers, answers, rewards (docs/design/quests.md). The narrator offers them with `quests().offerRandom`.
    QuestSystem& quests() { return *quests_; }
    const QuestSystem& quests() const { return *quests_; }

    // Faction goodwill, visitors, trade caravans, orbital traders and trade (docs/design/trade.md).
    // What the world's towns make, use and charge (docs/design/economy.md): the colony's sim with a world, else null.
    const Economy* economy() const { return economy_.get(); }
    Economy* economy() { return economy_.get(); }
    TradeSystem& trade() { return *trade_; }
    const TradeSystem& trade() const { return *trade_; }
    // The big city's pit (docs/design/arena.md); without one its state stays empty.
    ArenaSystem& arena() { return *arena_; }
    const ArenaSystem& arena() const { return *arena_; }
    // Who works and lives in the big city's rooms, and its garrison (docs/design/city-rooms.md, garrison.md).
    // How the big city on this map is broken (docs/design/city-breaking.md); null on every other map.
    CityDamage* cityDamage() { return cityDamage_.get(); }
    const CityDamage* cityDamage() const { return cityDamage_.get(); }
    CityLife& cityLife() { return *cityLife_; }
    const CityLife& cityLife() const { return *cityLife_; }
    // The big city's children (docs/design/town-children.md); null on every other map.
    const TownChildren* townChildren() const { return children_.get(); }
    LandingSystem& landing() { return *landing_; }
    const LandingSystem& landing() const { return *landing_; }
    StarPortSystem& starPorts() { return *starPorts_; }
    AirTraffic& airTraffic() { return *airTraffic_; }
    Facilities& facilities() { return *facilities_; }
    BinderSystem& binders() { return *binders_; }  // docs/design/binders.md
    const BinderSystem& binders() const { return *binders_; }
    SpecialWork& special() { return *special_; }
    const SpecialWork& special() const { return *special_; }
    const Facilities& facilities() const { return *facilities_; }
    FishingSystem& fishing() { return *fishing_; }  // fish stocks, fishing grounds, traps (docs/design/fishing.md)
    const FishingSystem& fishing() const { return *fishing_; }
    BoatSystem& boats() { return *boats_; }  // docs/design/boats.md
    const BoatSystem& boats() const { return *boats_; }
    OilSystem& oil() { return *oil_; }  // tar patches, pipes, the refinery (docs/design/oil.md)
    const OilSystem& oil() const { return *oil_; }
    PoolSystem& pools() { return *swimPools_; }  // swimming pools and swimmers (docs/design/pools.md)
    const PoolSystem& pools() const { return *swimPools_; }
    bool hasOilField() const;  // whether this map is on a tile with an oil field (placeOilField)
    Burials& burials() { return *burials_; }  // graves, funerals, what to do with a body (docs/design/burials.md)
    const Burials& burials() const { return *burials_; }
    GatheringSystem& gatherings() { return *gatherings_; }  // feasts, weddings, holidays (docs/design/gatherings.md)
    const GatheringSystem& gatherings() const { return *gatherings_; }
    const StarPortSystem& starPorts() const { return *starPorts_; }
    // Flying machines: the gunship and the riding drone (docs/design/aircraft.md).
    AircraftSystem& aircraft() { return *aircraft_; }
    const AircraftSystem& aircraft() const { return *aircraft_; }

    // Riding animals and ground vehicles (docs/design/riding.md).
    AbilitySystem& abilities() { return *abilities_; }
    const AbilitySystem& abilities() const { return *abilities_; }
    LevitateSystem& levitate() { return *levitate_; }
    const LevitateSystem& levitate() const { return *levitate_; }
    DreadSystem& dread() { return *dread_; }
    const DreadSystem& dread() const { return *dread_; }
    SpellSystem& spells() { return *spells_; }
    const SpellSystem& spells() const { return *spells_; }
    CycloneSystem& cyclones() { return *cyclones_; }
    const CycloneSystem& cyclones() const { return *cyclones_; }
    VolcanoSystem& volcano() { return *volcano_; }
    const VolcanoSystem& volcano() const { return *volcano_; }
    const TimeStopState& timeStop() const { return timeStop_; }
    PortalSystem& portals() { return *portals_; }
    const PortalSystem& portals() const { return *portals_; }
    GravitySystem& gravity() { return *gravity_; }
    const GravitySystem& gravity() const { return *gravity_; }
    SurgeSystem& surge() { return *surge_; }
    const SurgeSystem& surge() const { return *surge_; }
    WaveSystem& waves() { return *waves_; }
    const WaveSystem& waves() const { return *waves_; }
    MeteorSystem& meteors() { return *meteors_; }
    const MeteorSystem& meteors() const { return *meteors_; }
    MartialSystem& martial() { return *martial_; }
    const MartialSystem& martial() const { return *martial_; }
    PushSystem& push() { return *push_; }
    const PushSystem& push() const { return *push_; }
    Spares& spares() { return *spares_; }
    const Spares& spares() const { return *spares_; }
    const AbilityTuning& abilityTuning() const { return *abilityTuning_; }
    FrostSystem& frost() { return *frost_; }
    const FrostSystem& frost() const { return *frost_; }
    BlizzardSystem& blizzards() { return *blizzards_; }
    const BlizzardSystem& blizzards() const { return *blizzards_; }
    const CaptiveSystem& captives() const { return *captives_; }
    FrostNovaSystem& nova() { return *nova_; }
    const FrostNovaSystem& nova() const { return *nova_; }
    RootSystem& roots() { return *roots_; }
    const RootSystem& roots() const { return *roots_; }
    FlungSystem& flung() { return *flung_; }
    const FlungSystem& flung() const { return *flung_; }
    ThrowSystem& thrown() { return *thrown_; }
    const ThrowSystem& thrown() const { return *thrown_; }
    NestSystem& nests() { return *nests_; }
    const NestSystem& nests() const { return *nests_; }
    CustomsSystem& customs() { return *customs_; }  // docs/design/customs.md
    const CustomsSystem& customs() const { return *customs_; }
    CallerSystem& caller() { return *caller_; }  // docs/design/party-line.md
    const CallerSystem& caller() const { return *caller_; }
    FlightSystem& flight() { return *flight_; }
    const FlightSystem& flight() const { return *flight_; }
    GazeSystem& gaze() { return *gaze_; }  // docs/design/onlooker.md
    const GazeSystem& gaze() const { return *gaze_; }
    WallRunSystem& walls() { return *walls_; }  // docs/design/wall-running.md
    const WallRunSystem& walls() const { return *walls_; }
    GlideSystem& glide() { return *glide_; }
    const GlideSystem& glide() const { return *glide_; }
    AirdropSystem& airdrop() { return *airdrop_; }
    const AirdropSystem& airdrop() const { return *airdrop_; }
    WorkFlights& workFlights() { return *workFlights_; }
    const WorkFlights& workFlights() const { return *workFlights_; }
    RidingSystem& riding() { return *riding_; }
    const RidingSystem& riding() const { return *riding_; }

    // Taming, training, animal zones and pens (docs/design/husbandry.md).
    Husbandry& husbandry() { return *husbandry_; }
    // Fire, burning pawns, burnt ground and the home area (docs/design/fire.md).
    Fire& fire() { return *fire_; }
    const Fire& fire() const { return *fire_; }
    Gas& gas() { return *gas_; }
    const Gas& gas() const { return *gas_; }
    // Moving water: floods, burst tanks and pools (docs/design/flood.md).
    Flood& flood() { return *flood_; }
    const Flood& flood() const { return *flood_; }
    Breeding& breeding() { return *breeding_; }
    const Breeding& breeding() const { return *breeding_; }
    const Husbandry& husbandry() const { return *husbandry_; }

    // Colonists who snap when their mood is low: wander, binge, tantrum, berserk, leave (docs/design/mental-breaks.md).
    MentalBreakSystem& mentalBreaks() { return *mentalBreaks_; }
    const MentalBreakSystem& mentalBreaks() const { return *mentalBreaks_; }

    // Good-mood colonists get inspired: a legendary craft, a recruitment, a shooting frenzy (docs/design/inspirations.md).
    InspirationSystem& inspirations() { return *inspirations_; }
    const InspirationSystem& inspirations() const { return *inspirations_; }
    // Night skip and fast travel (docs/design/skip-travel.md).
    TravelSystem& travel() { return *travel_; }
    const TravelSystem& travel() const { return *travel_; }

    // God mode for testing (docs/design/god-mode.md).
    bool godMode() const { return godMode_.on; }
    const GodModeState& godModeState() const { return godMode_; }
    // Developer options for looking round the world (docs/design/dev-travel.md).
    const DevOptions& devOptions() const { return dev_; }
    // Fast travel (FastTravel.h), on the colony's sim: the places unlocked, and why the character can't go to one now (empty: it can).
    const FastTravelState& fastTravel() const { return fastTravel_; }
    const FastTravelRules& fastTravelRules() const { return fastTravelRules_; }
    std::string fastTravelProblem(uint32_t point) const;
    std::string fastTravelWarning(uint32_t point) const;  // what the player should know before going there; empty: nothing
    // The way home at a quest's end, while it is under way: how dark the picture is (0 to 1), and who came. Null otherwise.
    const HomeReturn* homeReturn() const { return fastTravel_.way.quest != 0 ? &fastTravel_.way : nullptr; }
    // Checkpoints (docs/design/saves.md): called between two steps, just before something that can't be taken back. `text` is what
    // the player reads ("before the bronze door"). Nothing in the game depends on it; replays and other maps have none.
    using SaveKeeper = std::function<void(const Sim& sim, const std::string& text)>;
    void setSaveKeeper(SaveKeeper keeper) { saveKeeper_ = std::move(keeper); }
    // The player's own mounts and what else they could take, on the colony's sim (docs/design/mount-calls.md).
    std::vector<CallView> mountCalls() const;
    const MountCallSystem& mountCallSystem() const { return *mountCalls_; }
    // The developer menu that makes events happen (docs/design/dev-events.md): everything that can, what it has made that is
    // not over yet, and what is left of one of those in plain words.
    std::vector<DevEventInfo> devEventList() const;
    // A weapon a person can hold (no machine's own gun, no turret's): what GodModeAction::Arm gives.
    bool handWeapon(DefId def) const;
    const std::vector<DevEventRecord>& devEventRecords() const { return devEvents_.records; }
    std::string devEventLeft(const DevEventRecord& record) const;

    // Blueprints, frames and taking buildings down (docs/design/construction.md).
    Construction& construction() { return *construction_; }
    const Construction& construction() const { return *construction_; }

    // Attunement, strain, focus and the powers of resonance (docs/design/resonance.md).
    ResonanceSystem& resonance() { return *resonance_; }
    const ResonanceSystem& resonance() const { return *resonance_; }
    PatchSystem& patches() { return *patches_; }
    const PatchSystem& patches() const { return *patches_; }

    // Power nets, generators, batteries and who has power (docs/design/power.md). Stepped at the end
    // of every step, after rooms (the sun needs roofs).
    PowerGrid& power() { return *power_; }
    const PowerGrid& power() const { return *power_; }

    // Other maps (W5, docs/design/other-maps.md): the tiles caravans have visited, each its own sim with
    // its own things (their ids are that sim's). Pawns there from the colony stay here as entities with
    // only an `AwayPawn` part. Null / empty without a world, and on another map itself.
    const std::vector<OtherMap>& otherMaps() const { return otherMaps_; }
    const Sim* otherMap(int tile) const;
    // One connected world (JoinedWorld.cpp): where a tile's map lies, its corner in metres from the colony's; false with
    // no joined world. `size` gets the map's cells a side.
    bool tilePlace(int tile, int& x, int& y, int& size) const;
    float tileRise(int tile) const;  // how high its own height 0 lies in the colony's (only the big city's isn't 0)
    const std::vector<SleepingMap>& sleepingMaps() const;
    const JoinedStats& joinedStats() const { return joinedStats_; }
    // For tools and tests: the tile's map now, kept awake with nobody there. Not saved.
    Sim* holdJoinedMap(int tile);
    // Called with each tile's map that is made or woken ahead, on its worker thread, before the map is let in: nobody else
    // touches that map meanwhile, so a picture of it can be got ready there. Never part of the state.
    void setMadeAhead(std::function<void(int tile, const Sim& map)> hook) { madeAhead_ = std::move(hook); }
    Sim* otherMap(int tile);
    // A tile's name: its settlement's, else its biome's label.
    std::string placeName(int tile) const;
    // Dry runs of a pod launch and a shuttle trip (TravelPlan.h): the command's own checks, changing nothing.
    bool checkLaunchPods(const PodCommand& command, std::string& error) const;
    // `pilot` is who would take the controls when nobody is on it.
    bool checkShuttleTrip(uint32_t aircraft, int map, int tile, Entity pilot, std::string& error) const;
    // The colonists who would get in now beside the one at the controls.
    std::vector<Entity> shuttlePassengers(uint32_t aircraft, int map, Entity pilot) const;
    double shuttleTripSeconds(int fromTile, int tile) const;
    // Whether a ship that long and wide can stand at (x, y) with its nose along `yaw`: free, open, even ground; and the nearest place
    // to (x, y) where it can (starship.md).
    bool roomToLand(float x, float y, float yaw, float length, float width) const;
    bool findRoomToLand(float x, float y, float length, float width, float& outX, float& outY, float& outYaw) const;
    // W6 (Settlements.cpp, docs/design/settlements.md): on another map of a settlement's tile (`world.visit`), builds the
    // faction's base and makes its people. The colony calls it once, when a caravan first walks onto the tile (after
    // linking the map's goodwill to its own); nothing to do on a tile without a settlement. False only for a sim that is
    // not another map, or a faction the defs lack.
    bool buildSettlement(std::string& error);
    // The colony attacking a settlement (Assault.cpp, docs/design/assault.md). On a settlement's map: the assault there.
    const AssaultState& assault() const { return assault_; }
    // Settlements the colony took, by world tile (sorted): razed on the world map. Every map keeps the colony's list.
    const std::vector<int>& razedSettlements() const { return razedTiles_; }
    bool settlementRazed(int tile) const;
    // For a town's own layout (docs/design/town-ai.md T6): a hold point of a defence line (0 wall, 1 inner, 2 keep), used
    // instead of the generated ones of that line, and pawns that defend the town beside the settlement's people. Both are
    // taken up when the next assault starts.
    void addAssaultHoldPoint(CellPos cell, int line);
    void addAssaultDefenders(const std::vector<Entity>& pawns);
    // AssaultCommand on this map: "attack" (a settlement at peace) or "allies" (`faction`'s military aid). False, with why.
    bool assaultCommand(const std::string& action, const std::string& faction, std::string& error);
    // AllyCommand on this map (docs/design/allies.md): asks a faction for fighters, or sends them home. False, with why.
    bool allyCommand(const AllyCommand& command, std::string& error);
    // What asking now would bring and cost here, or why it can't be done: for the window that asks.
    AllyTerms allyTerms(const std::string& faction, AllyPay pay, int size) const;

    // Towns (towns step 2, SimTowns.cpp, docs/design/town-ai.md): stamps a town layout (a TownLayouts def's JSON, Def::json()) on
    // this map with the layout's (0, 0) at `origin`: roads, the town wall and gate, stand-in buildings with their beds and
    // furniture, crop fields and the town's people, all owned by the town (TownOwned: the colony's pawns leave them alone).
    // From then on the town brain plans every resident's hour and the pawns walk to it. `town` is its id in towns().
    bool stampTown(const std::string& layoutText, const std::string& faction, CellPos origin, uint64_t seed, uint32_t& town,
                   std::string& error);
    // The town plan of a settlement whose faction has a town style (TownGen.h), sized to fit this map; no size: it
    // has none, or none of them fits.
    TownPlan townPlanOf(int settlement) const;
    // Where the first cell of a town of `size` metres goes on the map's floating island; x below 0 if it has no room there.
    CellPos islandCorner(int size) const;
    // Which town layout (a TownLayouts def) the world's settlement `settlement` gets (towns step 4, TownRules `world`):
    // 5 to 10 of the world's settlements are towns, picked by the world seed. Empty: an ordinary settlement base.
    std::string townLayoutOf(int settlement) const;
    // The town brain; null until a town is stamped (a colony game has none).
    TownBrain* towns() { return towns_.get(); }
    const TownBrain* towns() const { return towns_.get(); }
    TownLife& townLife() { return *townLife_; }
    const TownLife& townLife() const { return *townLife_; }
    EggLaying& eggLaying() { return *eggLaying_; }
    const EggLaying& eggLaying() const { return *eggLaying_; }
    bool townsAsleep() const;  // every town here goes on as numbers alone
    // The colony's sim steps another map with these (OtherMaps.cpp): one step of a map whose towns are asleep (false: they
    // are not, step it as ever), and their waking, before anybody of the colony comes.
    bool stepAsleep(bool tick);
    void wakeTowns();

    // Places to explore (Sites.h, docs/design/explore-sites.md): those on this map.
    SiteSystem& sites() { return *sites_; }
    const SiteSystem& sites() const { return *sites_; }
    // Energy domes (MechWarfare.h) and shield belts' bubbles: whether one stops something on its way between two points before
    // `maxT` of it, and where (`t`). `flyer`: see FieldFlyer. And an EMP pulse: every machine, turret and dome in `radius` (not `sourceFaction`'s, unless
    // `source` is none); returns how many.
    bool shieldStops(float x0, float y0, float z0, float x1, float y1, float z1, Entity launcher, float maxT, float damage,
                     float& t, FieldFlyer flyer = FieldFlyer::Shot);
    int empBurst(float x, float y, float z, int level, float radius, int stunSteps, Entity source, FactionId sourceFaction, bool quiet = false);
    // Shield belts (ShieldBelt.h, SimShieldBelts.cpp): the belt a pawn wears (kNoEntity none), whether its field is up,
    // whether it stops something (CombatSystem::beltStops asks this), and one burst at once by an EMP (false: none to burst).
    Entity beltWorn(Entity pawn) const;
    bool beltUp(Entity pawn) const;
    BeltResult beltStops(const BeltHit& hit);
    // The round field of a pawn's belt, up or not: its middle and radius (metres). It holds the whole body standing upright.
    BeltBubble beltBubble(Entity pawn) const;
    void gatherBelts();  // who wears one, for beltAcross: each step, and after a load
    // The first belt's bubble a stretch goes into from outside, before `maxT` of it (kNoEntity none), and where. Not that of
    // `by`, nor of one on the same side as it: friends' shots go through, unless they strike the wearer.
    Entity beltAcross(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float maxT, float& t) const;
    bool breakBelt(Entity pawn, float x, float y, float z);
    const BeltModel& belts() const;
    ClusterSystem& clusters() { return *clusters_; }
    const ClusterSystem& clusters() const { return *clusters_; }
    // A quest asks for one, on the colony's sim: on the home map it is built at once, on another tile when that tile's map
    // is made. Asking again with the same key changes nothing and succeeds. Works from the start of the game on.
    bool askSite(const SiteAsk& ask, std::string& error);
    // What has become of it; empty if nobody asked with that key.
    std::optional<SiteStatus> siteByKey(const std::string& key) const;
    // Changes who guards a place a quest asked for (SiteSystem::changeGuards), wherever it is; false when it is too late.
    bool changeSiteGuards(const std::string& key, float factor);
    // Quests that use the world (Errands.h).
    const ErrandSystem& errands() const { return *errands_; }
    // The railway over this map and its trains (Railway.h, Trains.h); null where none runs.
    const RailLayout* railway() const { return railway_.get(); }
    const HighwayLayout* highway() const { return highway_.get(); }  // the home world's (Highway.h); null where none runs
    const TrainSystem* trains() const { return trains_.get(); }
    // The city district this map is the ground of (CityGround.h); null on every other map.
    const CityGround* city() const { return city_.get(); }
    // The imperial ship's deck this map is (ShipDeck.h); null on every other map.
    const ShipDeck* shipDeck() const { return shipDeck_.get(); }

    // Hauling test: the middle of its stockpile zone (empty if no cell is walkable) and its pawns.
    const std::optional<CellPos>& stockpileCell() const { return stockpileCell_; }
    const std::vector<Entity>& haulers() const { return haulers_; }
    // Items not in a stockpile that takes them, carried ones included.
    int itemsLeft() const;
    const SimStats& stats() const { return stats_; }
    // Path requests go through its queue, which runs once per step (docs/design/pathfinding.md).
    Pathfinder& pathfinder() { return pathfinder_; }
    const Pathfinder& pathfinder() const { return pathfinder_; }
    DangerMaps& dangerMaps() { return dangerMaps_; }
    const DangerMaps& dangerMaps() const { return dangerMaps_; }
    // How tall a pawn is, metres, which decides how deep water is for it (docs/design/water.md): a person
    // 1.80 m times their looks' height, an animal 0.9 m times the square root of its body size (ours).
    float bodyHeightM(Entity pawn) const;
    // True when the pawn is in water past its shoulders: it swims, and can't roll, shoot or fight.
    bool pawnSwimming(Entity pawn) const;
    // UnstuckCommand: the nearest clear spot within 12 m (docs/design/earthworks.md "Stuck").
    bool unstuckPawn(Entity pawn, std::string& error);
    // True while an AI pawn sprints (sneed 2026-11-17, docs/design/controls.md): a fighter fleeing or charging into melee
    // (FighterSystem::sprinting) or carrying a downed friend to cover, or a colonist rescuing a downed colonist or beating
    // out a fire. Never the player's pawn (Unreal's sprint toggle sets its speed), visitors or animals.
    bool pawnSprinting(Entity pawn) const;
    // Walk, run or sprint now (docs/design/gait.md): the player's pick (a sprint out of stamina is a run), an AI pawn's
    // from what it does (sprinting, in a fight: run, else by its pace).
    Gait pawnGait(Entity pawn) const;
    // The gait numbers: Unreal moves the player's body at gaitRules().factor(gait) times its pace.
    const GaitRules& gaitRules() const { return gaitRules_; }
    // Catching its breath after a sprint: no stamina comes back before GaitState::breathUntil.
    bool pawnBreathing(Entity pawn) const;
    // The worst body part's health share, 0..1: the focus HP bar (docs/design/focus.md) and the colonist bar's health strip.
    float lowestPartHealth(Entity pawn) const;
    /** Share of all its hit points a pawn still has, 0 to 1 (zones: their mean; dead: 0). */
    float wholeHealth(Entity pawn) const;
    // The magnet gauntlets (docs/design/magnet-gauntlets.md): what an item weighs (its stack), and what the pawn holds.
    float magnetItemKg(Entity item) const;
    bool magnetHolding(Entity pawn, Entity* item = nullptr, float* kg = nullptr) const;
    // Crash landing (docs/design/crash-landing.md): -1 while the pawn waits in its pod, 0..1 through stepping out, 1 out.
    float podStepOut(Entity pawn) const;

private:
    float pawnMoveFactor(Entity pawn) const;  // see Sim.cpp
    void wireFacilities();
    void wireBinders();  // SimBinders.cpp
    bool orderSpecial(const Command& command, uint64_t id);  // SpecialOrderCommand, and orders to machines; true when it is dealt with
    void viewBinders(Snapshot& out) const;
    // After movement: sprinters spend stamina (GaitRules sprintStaminaPerSecond), and a sprint that ends starts the
    // breather (docs/design/gait.md).
    void gaitStep();
    // The magnet gauntlets and the landing pods (SimMagnet.cpp; magnet-gauntlets.md, crash-landing.md).
    Entity magnetShot(Entity pawn, DefId weapon, float ox, float oy, float oz, int level, CellPos startCell, float x, float y,
                      float z, bool player);
    bool magnetPutDown(Entity item, float x, float y, int level);
    void magnetStep();
    void podStep();
    // War machines' domes, EMP and hacking (SimMechWarfare.cpp, docs/design/mech-warfare.md).
    void mechWarfareStep();
    void empFromBlast(const Explosion& ex);
    void collapseShield(Entity pawn);
    void mechWarfareView(Entity entity, ThingView& view) const;
    // Shield belts (SimShieldBelts.cpp, docs/design/shield-belts.md).
    void shieldBeltStep();
    bool beltMayBeUp(Entity pawn) const;
    void beltEvent(EventType type, Entity pawn, Entity belt, float x, float y, float z, float amount);
    void shieldBeltView(Entity pawn, ThingView& view) const;
    // The war machines' own moves (SimMechMoves.cpp, docs/design/mech-moves.md).
    void mechMovesStep(size_t eventsFrom);
    const MechMoveSet& mechMovesOf(DefId def) const;
    float moveGap(Entity a, Entity b) const;
    std::vector<Entity> moveFoes(Entity machine, const Fighter& f, float reach, float arcCos, float dirX, float dirY) const;
    void moveBlow(Entity machine, const MechMoveSpec& m, Entity victim, float dirX, float dirY, float push);
    void startMechMove(Entity machine, MechMove& move, const MechMoveSet& set, int index, Entity target);
    void endMechMove(Entity machine, MechMove& move);
    void noteMechMove(Entity machine, const MechMoveSpec& m, float x, float y, float amount);
    void strikeMechMove(Entity machine, const MechMoveSpec& m, size_t blow);
    int raiseCost(DefId machine) const;
    std::vector<Entity> raisableWrecks(FactionId side, float x, float y, int level, float reach) const;
    void raiseWrecks(Entity machine, const MechMoveSpec& m, int index, float x, float y, const Fighter& f);
    bool mechMoveFits(Entity machine, const MechMove& move, const MechMoveSet& set, size_t index, const Fighter& f, Entity& target) const;
    int mechDrone() const;  // the strongest psychic drone an enemy machine gives off, -1 none
    void mechMoveView(Entity entity, ThingView& view) const;
    void hashMechMove(Entity e, StateHasher& h) const;
    mutable std::vector<MechMoveSet> moveSets_;  // by Things def, read once; never saved
    // Jump packs and flying machines (Aircraft.cpp's Sim part, SimFlight.cpp).
    void applyFlightCommand(const Command& command, uint64_t id);
    void jumpPackStep();
    // SimOil.cpp (docs/design/oil.md): the oil system's links, the tile's field, vehicles filled from their rider's bag.
    void wireOil();
    // Fishing and boats (SimBoats.cpp).
    void wireWaters();
    void stepWaters(bool calendar);
    void applyWaterOrder(const WaterOrderCommand& command, uint64_t id);
    void landForPlayer(Entity pawn, const FishHaul& haul);
    uint32_t helmOf(Entity pawn) const;
    void writeWaters(Snapshot& out) const;
    bool tileHasSea(int tile) const;
    bool checkVoyage(uint32_t craft, const Sim& from, int tile, std::string& error) const;
    void putToSea(ShuttleTrip& trip);
    bool comeInFromSea(ShuttleTrip& trip, const std::vector<Entity>& crew, std::string& error);
    void placeOilField();
    void vehicleFuelStep();
    Entity wornJumpPack(Entity pawn) const;
    void putRiderDown(Entity pawn, float x, float y, float fromZ = 0.0f);  // fromZ: over a floating rock's top it is that
    // A rider thrown off a ground vehicle (rolled over or crashed): put down, knocked down away from the vehicle and,
    // flung on at the speed it had (docs/design/thrown-bodies.md).
    void throwRiderDown(Entity pawn, float x, float y, float fromX, float fromY, float vx, float vy);
    // True when this AI pawn would sprint by what it does (pawnSprinting before stamina is looked at).
    bool pawnWantsSprint(Entity pawn) const;
    GaitRules gaitRules_;
    std::vector<Entity> gaitOrder_;  // gaitStep's scratch list
    std::vector<Entity> tameRunners_;  // handlers a failed taming turned an animal on, this step (run once the jobs are done)
    void dropLostDecks();  // what stood on a bridge that fell into deep water is gone (docs/design/roads-bridges.md)
    // Buildings wrecked by damage (docs/design/destruction.md): noted just before they go, then at the end of the step,
    // once the footprint is free, their rubble and leftovers are laid and a BuildingWrecked is sent.
    void noteWreck(Entity building, bool lookOnly = false);
    void settleWrecks();
    bool takeIntoBag(Entity pawn, Entity item, int count, std::string& error);  // Inventory.cpp
    // Takes a dead machine's core (sneed 2026-12-10, PawnCarrier::canLootCore): into the bag if it fits, else on the ground
    // by the pawn. The wreck stays, marked CoreTaken. Inventory.cpp.
    bool lootCore(Entity pawn, Entity wreck, std::string& error);
    void autoPickUp();                                                          // Inventory.cpp
    friend class NewcomerSystem;   // somebody who wants to live with the colony (Newcomers.h)
    friend class TravellerSystem;  // somebody who walks up with a quest: visits, raids, animals (Travellers.h)
    friend class ErrandSystem;   // quests that use the world: every map, caravans, towns and raids (Errands.h)
    friend class CustomsSystem;  // what each faction likes, says and keeps (Customs.h)
    friend class CallerSystem;   // the Party Line's calls (Caller.h)
    friend class GatheringSystem;  // feasts and weddings: people, guests, food, moods (Gatherings.h)
    friend class NestSystem;  // nests of a people that lives on the map (Nests.h)
    friend class ClusterSystem;  // Remnant clusters: builds, wakes and works them with the sim's systems (MechClusters.h)
    friend class SiteSystem;     // places to explore: builds and runs them with the sim's systems (Sites.h)
    void stepTowns();
    // SimTowns.cpp: a resident's pawn takes real jobs; the town's items counted on the map; the brain's stores put back on
    // the map (`change`: more to spawn, fewer to take away); the bills for the town's orders; the colony's no-go areas.
    void townMakeWorker(uint32_t town, uint32_t resident);
    std::map<std::string, int> townMapStock(uint32_t town) const;
    void townStockToMap(uint32_t town, const std::map<std::string, int>& change);
    void townBills(uint32_t town);
    void townOffer(uint32_t town);  // the trader's stock and silver set from the town's spare goods (T5)
    void townAreas();
    void townsAfterLoad();  // Save.cpp: puts back TownWorker on the towns' working pawns and the no-go areas
    // SimTownLife.cpp: what makes a town worth watching, its repairs, and how it goes on while nobody is there.
    void wireTownLife(uint64_t seed);
    void townLoses(Entity thing);                      // one of its things is about to be destroyed
    void townHasBuilt(Entity building);                // its builders put one back
    void townCountsFloors(Town& t);                    // the upper floors its houses lack go on the list of what is missing
    void townRebuild(Town& t);                         // plans what was lost again, as far as goods and builders go
    void townBuys(Town& t);                            // goods for the repairs, from passing merchants, once a day
    bool townPutUp(Town& t, const TownLost& lost);     // at once, as if it had been built while nobody looked
    void townLooksOut(Town& t);                        // an enemy town sees the colony coming
    void townsHurt(size_t firstEvent);                 // a hostile town's person was hurt: the alarm
    bool townUnaware(uint32_t visit) const;            // an enemy town that hasn't seen the colony yet (Assault.cpp)
    void townPlacePeople(Town& t);                     // everyone where the hour's plan has them
    void townSleeps(Town& t);
    void townWakes(Town& t);
    void townWatchEmpty(Town& t);                      // nobody of the colony here for a while: it goes to sleep
    void startDebugTown();  // SimSettings `town`: the layout east of the map's middle, for TownRules `debugFaction`
    void clearForTown(const std::string& layoutText, CellPos origin);  // the ground of a styled town
    void townHoldPoints(uint32_t town);  // its gate, towers and hall for the defenders' commander (Assault.cpp)
    // The corner of the most open sizeX by sizeY rectangle, nearest the middle, `margin` cells from the map's edge
    // (Settlements.cpp): where a settlement or town is built.
    CellPos openSquare(int sizeX, int sizeY, int margin) const;
    friend class SimSaveAccess;  // saves read and restore the private state (Save.h)

    struct EmptyStart {};
    // A sim with its map and nothing else: no hauling test. Sim(settings, defs) adds the test's
    // stockpile, items and pawns; loading a save restores them from the file instead.
    Sim(const SimSettings& settings, std::shared_ptr<const DefDatabase> defs, EmptyStart);

    void applyCommand(const Command& command, uint64_t id);
    void applySleepCommand(const SleepCommand& sleep, uint64_t id);
    bool applyGearChoice(const GearChoiceCommand& choice, std::string& why);
    std::vector<DefId> ammoWanted(Entity pawn) const;  // SimAmmo.cpp: what a colonist fetches by itself
    bool takeAmmo(Entity pawn, Entity item, std::string& why);
    // One game second. `keepEvents`: the events of the steps before it in this Sim::step stay (a skip's batch).
    // `tick`: whether the calendar moves on this step; -1 lets the day length decide (another map
    // is told by the colony's, so the two keep the same time).
    void stepOnce(bool keepEvents, int tick = -1);
    // Time standing still (SimTimeStop.cpp, abilities.md "Time stop"): a step in which only the caster and what they have let
    // loose go on, here or on another map of ours; when it is on, and when it is over.
    void setUpTimeStop();
    void stepStill();
    void shiftOwnClock(Entity pawn, int by);
    void stepHitStop();
    bool standsStill(const Command& command) const;
    void openTimeStop();
    void timeRunsOn(const char* why);
    bool stoppedElsewhere() const;
    void writeTimeStop(Snapshot& out) const;
    void commandFailed(uint64_t id, std::string message);
    // ClimbCommand (U17): sets the controlled pawn off up or down the stairs or ladder at its cell.
    bool startClimb(Entity pawn, float dx, float dy, std::string& error);
    // A fall too high to roll off (ParkourSystem's hard landing): the body is hurt and knocked flat, then gets up.
    void hardLanding(Entity pawn, float height, float ux, float uy);
    void placeStockpileAndThings();
    // W5 (OtherMaps.cpp): a caravan on another tile walks onto its map, made the first time.
    bool visitMap(int caravan, std::string& error);
    // Trips by flying machine (ShuttleTrips.cpp, outland.md step 3).
    bool startShuttleTrip(uint32_t aircraft, int map, int tile, std::string& error);
    void stepShuttleTrips();
    // The colony's starship (StarshipFlight.cpp, starship.md). `starshipCraft` finds it and the map it is on.
    void stepShuttleGuns();
    void stepStarship();
    void stepStarshipGuns(Sim& at, const Aircraft& ship);
    const Aircraft* starshipCraft(const Sim*& at) const;
    bool starshipCommand(const StarshipCommand& command, std::string& error);
    bool boardStarship(Entity pawn, std::string& error);
    bool leaveStarship(Entity pawn, std::string& error);
    bool moveStarshipStores(bool up, std::string& error);
    bool starshipRamp(int fromTile, Entity pawn, int toTile, CellPos spot, std::string& error);
    float starshipTripFuel(int fromTile, int tile) const;
    // Assault.cpp (docs/design/assault.md).
    void refreshAllies();
    void viewConvoys(std::vector<ConvoyView>& out) const;  // Convoys.h, for the snapshot
    bool nearestHome(const std::string& faction, int& tiles, int& edge) const;  // its nearest standing settlement (AllySystem)
    void stepAssault();
    void razeSettlement(int tile);
    void noteAssaults(OtherMap& map);
    const Visit* assaultSettlement() const;
    void assaultEvent(EventType type, int count, std::string message);
    CellPos assaultSpot(CellPos want, int search) const;
    void planAssaultPoints(const AssaultRules& rules);
    void assaultGarrison(std::vector<Entity>& all, std::vector<Entity>& able) const;
    void startAssault(const Visit& settlement, const AssaultRules& rules);
    int assaultAttackers(float& mx, float& my) const;
    void endAssault(AssaultPhase outcome);
    void hashAssault(StateHasher& h) const;
    OtherMap* makeOtherMap(int tile, std::string& error);  // the tile's map, made the first time
public:
    const std::vector<ShuttleTrip>& shuttleTrips() const { return shuttleTrips_; }
private:
    // Makes the Home area's cells again (Areas kHomeArea).
    void refreshHomeRange();
    std::vector<uint8_t> homeRangeCells() const;
    // A caravan formed by colonists on another map; it comes back here once it sets out.
    bool formOnMap(int tile, const std::vector<Entity>& pawns, const std::vector<Entity>& items, int destination,
                   int& formed, std::string& error);
    // Steps every other map once, then takes over the caravans that left them.
    void stepOtherMaps();
    // One connected world (JoinedWorld.cpp).
    bool joined() const { return settings_.world.joined && !settings_.world.visit && outerLand_ != nullptr; }
    SimSettings otherMapSettings(int tile) const;
    void adoptOtherMap(int tile, int64_t madeAt, std::unique_ptr<Sim> sim, bool fresh);
    void linkOtherMap(Sim& map, int tile);
    // SimRoadTraffic.cpp: people on the roads from map to map, and the colony's days in town.
    void passRoads();
    bool passRoad(Sim& from, int fromTile, const RoadRun& run, Sim& to, int toTile);
    void stepOutings(bool atOnce);
    bool trafficCommand(const TrafficCommand& command, std::string& error);
    void stepJoined();
    // What people leave behind on a map: buildings, things, felled trees, dug rock and earth, floors and roads, zones. Not
    // beasts, grass, blood or footprints.
    uint64_t joinedPrint() const;
    bool joinedPlace(int tile) const;  // a town, or a place somebody asked for
    void prepareMap(int tile);
    Sim* letInMap(int tile);
    void finishPacking() const;  // waits for the maps being packed into their saves
    void sleepMaps(const std::vector<int>& near);
    void crossTiles();
    void layCityFlat();
    bool crossTo(int fromTile, Entity pawn, int toTile, float x, float y);
    void callOver(int fromTile, int toTile, float x, float y, Entity prey);
    void stepChases(const JoinedWorldRules& rules);
    void passShots();
    Sim* joinedMap(int tile);  // the colony's own too; null: not live
    bool otherMapQuiet(const OtherMap& map) const;
    void catchUp(int64_t fromSecond, int64_t toSecond, bool clock);
    void takeCaravanFrom(OtherMap& map, int caravan);
    // A new map of `tile`: the places quests asked for there, or by chance one of its own (Sites.cpp).
    void buildAskedSites(int tile, Sim& map);
    void furnishShipDeck();
    // Places drawn from a seed on a map of their own (DrawnPlaces.cpp, great-temple.md): their gates, traps and guards; the quests'
    // keys for them; and the way in and out, taken at the end of the step it was asked for in.
    void furnishTiers();
    void nameDrawnPlaces(int tile, Sim& map);
    void stepPassages();
    bool walkPassage(int fromTile, Sim& from, Entity pawn, const std::string& to, std::string& error);
    void shareStarshipDeck(Sim& home);
    // The sim whose starship may stand on this map: the colony's own.
    Sim& starshipOwner() { return starshipHome_ != nullptr ? *starshipHome_ : *this; }
    void starshipStruck(Sim& at, const AirHit& hit);
    void starshipBlast(Sim& at, const Explosion& ex);
    bool starshipInReach(Sim& at, FactionId side, float x, float y, float range, FighterMachine& out);
    void relaySiteEvents(const Sim& map);
    void hashOtherMaps(StateHasher& h) const;
    void writeOtherMaps(std::vector<OtherMapView>& out) const;
    // Transport pods (PodArrivals.cpp): PodCommand, and landing the flights that came down this step.
    void applyRideCommand(const RideCommand& command, uint64_t id);  // SimRiding.cpp
    // The mounts and vehicles a raid brings (its faction's `raidMounts`).
    void mountRaiders(const std::vector<Entity>& raiders, const std::string& faction, float points, uint32_t squad);
    void giveRides(const std::vector<Entity>& people, const std::string& faction);
    bool roomForMachine(CellPos home, CellPos& spot);
    void setUpRiding();
    void setUpFlight();  // SimWings.cpp
    void showFlight(Entity entity, ThingView& view) const;
    void showWallRun(Entity entity, ThingView& view) const;
    void showGaze(Entity entity, ThingView& view) const;
    void showClimber(Entity entity, ThingView& view) const;
    void showNests(Snapshot& out) const;
    void writeRiders(Snapshot& out) const;
    void applyPodCommand(const PodCommand& command, uint64_t id);
    void applyScannerCommand(const ScannerCommand& command, uint64_t id);
    void applyGliderCommand(const GliderCommand& command, uint64_t id);  // SimWings.cpp
    // SimAbilities.cpp (docs/design/abilities.md).
    void setUpAbilities();
    void applyAbilityCommand(const AbilityCommand& command, uint64_t id);
    bool devGrant(Entity pawn, const std::string& key, bool on, std::string& why);
    void writeAbilities(Snapshot& out) const;
    // SimSpells.cpp: fireball and thunderbolt, and what people can see coming (abilities.md).
    void setUpSpells();
    bool parcelStops(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float& t);  // a dome, a parcel of cold or flame
    void writeSpells(Snapshot& out) const;
    void showLevitation(Entity entity, ThingView& view) const;  // SimWings.cpp
    void showGlide(Entity entity, ThingView& view) const;
    void applyInventoryCommand(const InventoryCommand& command, uint64_t id);  // Inventory.cpp
    // God mode (GodMode.cpp): the command, and each step while on every plan building itself.
    void applyGodModeCommand(const GodModeCommand& command, uint64_t id);
    // Roads (SimRoads.cpp): the command, planning a road's floors, and each step's blasts, relaid cells and scorch.
    void applyRoadCommand(const RoadCommand& command, uint64_t id);
    void applyDepartmentCommand(const DepartmentCommand& command, uint64_t id);
    int planRoadFloors(int repairing = -1);  // `repairing`: a road whose craters are planned even with repair off
    void stepRoads(size_t eventsFrom);
    void stepGodMode();
    // Dev travel (DevTravel.cpp): the main pawn to a world tile at once, and the two safety switches on every map.
    bool devTravel(int tile, std::string& error);
    // One pawn from a map to another at once, with what god mode gave it, keeping its place at home; near `spot`. kNoEntity: it couldn't.
    Entity walkAcross(int fromTile, Entity pawn, int toTile, CellPos spot, CellPos& at, std::string& error);
    // And several together, in the same order; empty: they couldn't.
    std::vector<Entity> bringAcross(int fromTile, const std::vector<Entity>& pawns, int toTile, CellPos spot, CellPos& at, std::string& error);
    void setDevOptions(bool safe, bool peace);
    // Twisters and cyclones (SimCyclones.cpp).
    void setUpCyclones(uint64_t seed);
    void stepCyclones();
    void applyCycloneCommand(const CycloneCommand& command, uint64_t id);
    void writeCyclones(Snapshot& out) const;
    void setUpVolcano(uint64_t seed);  // SimVolcano.cpp
    void placeVolcano();
    void stepVolcano();
    void applyVolcanoCommand(const VolcanoCommand& command, uint64_t id);
    void writeVolcano(Snapshot& out) const;
    // Developer events (DevEvents.cpp).
    void applyDevEventCommand(const DevEventCommand& command, uint64_t id);
    bool fireDevEvent(const DevEventCommand& command, std::string& error);
    bool makeDevEvent(const DevEventCommand& command, std::string& label, std::string& error);
    bool clearDevEvent(uint32_t id, std::string& error);
    void clearDevEnemies();
    void devRemoveSquads(const std::vector<uint32_t>& ids);
    bool devRemovePawn(Entity pawn);
    void devRemoveThing(Entity thing);
    bool devTaken(Entity thing) const;
    void tagDevSpawned(Entity thing, uint32_t event);
    void devFallLanded(uint32_t fall, Entity made);  // from ClusterSystem
    void followDevEvents();
    // "Fights and targets" (DevFights.cpp).
    void addDevFights(std::vector<DevEventInfo>& out) const;
    bool makeDevSides(const DevEventCommand& command, std::string& error);
    bool makeDevTargets(const DevEventCommand& command, std::string& error);
    void markDevPeople();  // DevStill and DevApart: never saved, they follow from DevSpawned and its record
    void stepDevEvents();
    void guardPawns();  // whom nothing hurts: the main pawn with that developer option on, the starship's pilot
    void shareDevOptions();  // dev_'s switches to this sim's systems
    void stepDevOptions();
    void dropDevMaps();
    // FastTravel.cpp. The player's own character and the map it stands on (`pawn` none: dead or on the road).
    struct Traveller {
        Sim* from = nullptr;
        int tile = -1;
        Entity pawn = kNoEntity;
    };
    Traveller findTraveller();
    bool partyComes() const;                                         // FastTravel.cpp: somebody of the party goes along
    bool withCompany(const Traveller& she, float metres) const;      // StoryCity.cpp: somebody else of the colony's is near her
    void stepCompany(const Quest& quest, const Def& def);
    bool freeTraveller(const Traveller& t, std::string& error);  // off its mount or machine; false: it can't be
    const TravelPoint* travelPoint(uint32_t id) const;
    void stepFastTravel();
    // SimParty.cpp (docs/design/party.md), on the colony's sim.
    void sharePartyLead();
    void stepParty();
    void partyGlide(Entity pawn, float x, float y);
    void partyTravellers(const Sim& map, std::vector<Entity>& with) const;
    static void partyFree(Sim& map, const std::vector<Entity>& with);
    void bringParty(int fromTile, int toTile, Entity lead);
    void gatherParty(Entity lead);
    static void placeParty(Sim& map, const std::vector<Entity>& with, CellPos round);
    static void partyArrived(Sim& map, const std::vector<std::pair<Entity, Entity>>& moved);
    static void partyForget(PartyMember& m);
    bool partyCommand(const PartyCommand& c, std::string& error);
    bool partyHome(const std::vector<std::pair<int, Entity>>& who, std::string& error);
    int partyLeadTile_ = -2;        // where he was a step ago: -1 the colony's map, -2 nowhere. Not saved
    bool partyWalkedOver_ = false;  // he went over a line between two tiles on his own feet or wheels since then
    std::string travellerFight(const Traveller& t) const;
    CellPos arrivalWant(const Traveller& t, const TravelPoint* to) const;
    bool standsClear(CellPos c) const;  // a person can arrive there, with room to step away
    bool freeSpotNear(CellPos want, CellPos& spot);
    std::vector<CellPos> freeSpotsRound(CellPos spot, int count) const;  // clear cells one can walk to from `spot`, nearest first
    void putAt(Entity pawn, CellPos cell);
    Entity enterMap(const Traveller& t, Sim& map, int toTile, CellPos spot, std::string& error);
    bool travelToPoint(uint32_t point, std::string& error);
    void putAbout(Entity pawn, CellPos round, int gap, std::vector<CellPos>& taken);
    bool fetchHome(const Quest& quest, const Def& def);  // begins it; true once nobody is left out there
    void stepHomeReturn();
    bool bringEverybody(HomeReturn& way, std::string& error);
    // QuestStages.cpp: what a quest's step sends at you, and the checkpoints.
    Sim* questMap(const Quest& quest, const Def& def, const std::string& path, Site** site);
    bool sendFight(const Quest& quest, const Def& def, const std::string& path);
    bool fightOver(const Quest& quest, const Def& def, const std::string& path);
    void arriveAt(const Quest& quest);  // somebody is the first to get to its place
    void watchSavePoints();
    void keepSavePoint();
    bool raiseCityPresets(std::string& error);  // the city's pre-made buildings, as finished ones (CityPresets.cpp)
    void stepCityLines();  // on foot from one district of the city into the next (CityLines.cpp)
    void hashFastTravel(StateHasher& h) const;
    // SimMountCalls.cpp (docs/design/mount-calls.md), on the colony's sim.
    struct OwnBody {
        Sim* on = nullptr;
        int tile = -1;
        Entity animal = kNoEntity;
        uint32_t craft = 0;
        bool dead = false;
        bool ridden = false;
        bool offMap = false;  // with a caravan, in a pod
        float hp = 1.0f;
    };
    OwnBody ownBody(uint32_t mount);
    void readBody(OwnBody& body) const;  // how it is, by its map and its animal or craft
    Traveller mountCaller();  // whom the player controls, and where
    bool callMount(const MountCallCommand& command, std::string& error);
    bool callOne(uint32_t mount, const MountCallCommand& command, const Traveller& t, std::string& error);
    OwnBody riddenBody(const Traveller& t);    // what it sits on, if that can be called
    std::string whyNotMine(const OwnBody& body) const;  // empty: the player can make it one of their mounts
    uint32_t claimMount(const OwnBody& body);  // one of the player's from now on
    void forgetMount(uint32_t mount, const OwnBody& body);
    void mountGone(CallRecord& r, const OwnBody& body);  // dead or lost: none can be called for a while
    void putMountAway(CallRecord& r, const OwnBody& body);  // off its map, kept
    bool bringMount(CallRecord& r, OwnBody& body, const Traveller& to, const std::vector<std::pair<float, float>>& way);
    void stepMountCalls();
    void godModeGiveWeapons(Entity pawn);
    void godModeTakeWeapons();
    bool godModeArm(Entity pawn, const std::string& weapon, std::string& error);
    bool godModeMake(Entity building, const std::string& recipe, std::string& error);
    bool launchPods(const PodCommand& command, std::string& error);
    void landPods();
    void landFlight(PodFlight& flight);
    void pruneDesignations();
    void startScenario();
    // A scenario's `landingClearRadiusM` (docs/design/new-game.md): moves the landing to the spot with the fewest trees
    // and tall plants near the map's middle, then clears them round it, so the people and the cargo land in the open.
    void clearLandingSite(const Def& scenario);
    // One colonist of the scenario at a cell (Scenario.cpp); kNoEntity and a setup error if it fails.
    Entity makeScenarioColonist(const Def& scenario, CellPos cell, uint64_t colonistSeed, bool protagonist);
    // Dresses a colonist who joins later as the scenario's first ones are (nudists excepted).
    void dressJoiner(Entity pawn, uint64_t seed);
    // RerollColonist: another starting colonist in the same place, before the first step.
    bool rerollColonist(int slot, std::string& error);
    // EditColonist: names, gender and the creator's look of a starting colonist, before the first step.
    bool editColonist(const EditColonistCommand& edit, std::string& error);
    // SetColonistTraits: a starting colonist's traits from the scenario's point pool, before the first step.
    bool setStartingTraits(const SetColonistTraitsCommand& command, std::string& error);

    // Gives a new pawn its looks if it is humanlike (its def names no other intelligence).
    Entity makeJoiner(CellPos cell, uint64_t seed);
    // Somebody a quest is about (Errands.h): a joiner with this name, marked QuestGuest.
    Entity makeQuestGuest(CellPos cell, const GuestInfo& who);
    // An order to a guest of the colony (Travellers.h). For a group with some in it, `others` is the same without them.
    bool guestOrdered(const Command& command, std::optional<Command>& others) const;
    void writePlaces(std::vector<struct KnownPlaceView>& out) const;
    void giveLooks(Entity pawn, uint64_t seed, bool female, const std::string& lineage);
    // Gives a new colonist a nickname and first name nobody on this map has (makeColonistNameUnique).
    // The railway of this map, laid into its ground (SimRailway.cpp); null where none runs. For the constructor.
    std::unique_ptr<RailLayout> makeRailway();
    std::unique_ptr<HighwayLayout> makeHighway();
    std::function<float(float, float)> sharedEdge(float overWater, float overLand) const;
    // Trains move, people wait for them to pass.
    void stepTrains();
    void joinRails();      // SimTrainRide.cpp
    void planGates();      // RouteGates.cpp
    void stepPassengers();
    bool boardTrain(Entity pawn, uint32_t craft, std::string& error);
    bool takeTrainSeat(Entity pawn, uint32_t craft, int seat, std::string& error);
    bool leaveTrain(Entity pawn, std::string& error, bool moving = false);
    void sitInTrain(Entity pawn, const TrainSeat& seat);
    void crossTrains();    // passengers over the line to the next tile
    void stepTrainFolk();  // the towns' people on the trains (SimTrainFolk.cpp)
    void crossTrainFolk();
    void fillTrain(uint32_t craft, int tile);
    void trainFolkOff(uint32_t craft, int tile);
    void hashTrainFolk(StateHasher& h) const;
    bool onTrain(Entity pawn) const;
    // How many metres a side the town on this tile takes up, 0 without one.
    int townSizeHere() const;
    // Where a town of this size goes: beside its station, else on the most open ground.
    CellPos townSquare(int sizeX, int sizeY, int margin) const;
    void makeNameUnique(Colonist& colonist, uint64_t seed) const;
    // Makes (again) the genes of a pawn that has looks, from its lineage.
    void giveGenes(Entity pawn);

    SimSettings settings_;
    // What everyday motion each pawn plays and where its body goes meanwhile (SimMotions.cpp), into a finished snapshot.
    void addMotions(Snapshot& out) const;
    // What somebody held does with nothing to do (Captives.h). False: nothing of its own.
    bool heldMotion(const HeldPawn& held, const ThingView& v, MotionView& out) const;
    void makeCaptives();

    std::shared_ptr<const DefDatabase> defs_;
    MotionBook motionBook_;  // read from the defs, never saved
    // The world, its start tile's site and the biome come before the map: the map's seed is the site's.
    std::unique_ptr<World> world_;
    uint64_t worldHash_ = 0;
    std::optional<WorldSite> site_;
    std::string biome_;
    std::unique_ptr<Procgen> procgen_;
    std::unique_ptr<TerrainRules> terrainRules_;
    Map map_;
    std::unique_ptr<RailLayout> railway_;  // shaped into the map before anything reads it
    std::unique_ptr<HighwayLayout> highway_;  // the same, after the railway
    std::unique_ptr<TerrainDress> terrainDress_;
    Pathfinder pathfinder_;
    DangerMaps dangerMaps_;  // danger-aware paths: one shared map per side (docs/design/danger-paths.md)
    std::unique_ptr<Zones> zones_;
    std::unique_ptr<Things> things_;
    std::unique_ptr<Plants> plants_;
    std::unique_ptr<Weather> weather_;
    std::unique_ptr<Mineables> mineables_;
    std::unique_ptr<DeepResources> deepResources_;
    std::unique_ptr<Designations> designations_;
    std::unique_ptr<MovementSystem> movement_;
    std::unique_ptr<Rooms> rooms_;
    std::unique_ptr<PowerGrid> power_;
    std::unique_ptr<Lights> lights_;
    std::unique_ptr<Windows> windows_;  // docs/design/windows.md
    std::unique_ptr<GlassHouses> glassHouses_;  // docs/design/glass-houses.md, after rooms_ and windows_
    std::unique_ptr<TemperatureSystem> temperature_;  // after rooms_ and health_
    std::unique_ptr<Farming> farming_;                // after temperature_, lights_ and zones_
    std::unique_ptr<SpoilageSystem> spoilage_;        // after temperature_ and roomStats_
    std::optional<float> outdoorOverride_;
    StepProfile* profile_ = nullptr;
    DoorNumbers doorNumbers_;  // for the snapshot's door animation
    std::vector<uint8_t> doorHead_;  // per def id: building.doorHead, the upper storey of a tall door
    std::unique_ptr<HealthSystem> health_;
    std::unique_ptr<WoundViews> woundViews_;  // for the snapshot's wounds
    std::unique_ptr<NeedsSystem> needs_;
    std::unique_ptr<MoodSystem> mood_;
    std::unique_ptr<RecreationSystem> recreation_;
    std::unique_ptr<DrugSystem> drugs_;  // after health_, needs_ and mood_
    std::unique_ptr<ResearchSystem> research_;
    std::unique_ptr<MedicineSystem> medicine_;
    std::unique_ptr<SurgerySystem> surgery_;
    std::unique_ptr<TalentSystem> talents_;
    std::unique_ptr<TraitBook> traits_;
    std::unique_ptr<CombatSystem> combat_;
    std::vector<Entity> beltWearers_;  // who wears a belt, from the last step
    std::unique_ptr<ExplosiveSystem> explosives_;  // after combat_ and health_
    std::unique_ptr<ApparelSystem> apparel_;  // after combat, which it uses
    std::unique_ptr<CraftingSystem> crafting_;  // after apparel_ and zones_
    std::unique_ptr<RepairSystem> repair_;      // after apparel_ and combat_
    std::map<FactionId, std::unique_ptr<ThreatMap>> threatMaps_;
    GameTime time_;
    // How far the calendar is toward its next second: kBaseDayMinutes is added every step, and the
    // calendar moves on once it reaches time_.dayMinutes (the day length now: SimSettings::dayMinutes
    // until a SetDayLengthCommand).
    int calendarAcc_ = 0;
    Rng rng_;
    uint64_t groundHash_;  // map content hash before anything was built
    std::optional<CellPos> stockpileCell_;
    std::vector<Entity> haulers_;
    SimStats stats_;
    std::unique_ptr<Construction> construction_;
    std::unique_ptr<JobSystem> jobs_;  // after everything it holds a reference to
    std::unique_ptr<FighterSystem> fighters_;  // after the job system
    std::unique_ptr<Floors> floors_;           // C17; filth and room stats read the floors
    std::unique_ptr<Filth> filth_;
    std::unique_ptr<Roads> roads_;             // after the floors
    uint64_t roadFloorsSeen_ = ~uint64_t{0};
    std::unique_ptr<BaseWear> baseWear_;       // stains, moss, scuffs, soot and paths (base-wear.md)
    std::unique_ptr<Grime> grime_;             // dirt and blood on bodies (grime.md)
    std::unique_ptr<RoomStats> roomStats_;
    std::unique_ptr<WildlifeSystem> wildlife_;  // before animals_
    std::unique_ptr<AnimalSystem> animals_;
    std::unique_ptr<UpperFloors> upperFloors_;  // M1
    std::unique_ptr<Areas> areas_;                // allowed areas, before the job system uses them
    std::unique_ptr<DepartmentSystem> departments_;  // after areas_, jobs_, apparel_ and drugs_
    std::unique_ptr<StockKeeper> stock_;             // after departments_
    std::unique_ptr<JobTitles> jobTitles_;           // after jobs_ and departments_
    std::unique_ptr<RoofCollapse> roofCollapse_;  // M3, after the rooms and the job system
    std::unique_ptr<PitchedRoofs> pitchedRoofs_;  // slanted roofs on ceilings (sneed 2026-12-07)
    std::unique_ptr<RaidSystem> raids_;        // after the fighters
    std::unique_ptr<SquadSystem> squads_;      // after the fighters
    std::unique_ptr<PlayerParty> party_;       // after the fighters, riding, aircraft and carrying
    std::unique_ptr<CommanderSystem> commander_;  // after the squads and the raids
    std::unique_ptr<MonsterSystem> monsters_;  // after raids_ and animals_
    std::unique_ptr<HauntSystem> haunts_;
    std::unique_ptr<RiftSystem> rifts_;          // after haunts_ and combat_
    std::unique_ptr<MoundSystem> mounds_;        // after monsters_
    std::unique_ptr<PrisonerSystem> prisoners_;  // after the raids
    std::unique_ptr<Economy> economy_;           // null on other maps and without a world
    std::unique_ptr<TradeSystem> trade_;         // after the raids
    std::unique_ptr<AllySystem> allies_;         // after the raids, their commander and the trade system
    std::unique_ptr<EggLaying> eggLaying_;       // the races whose women lay eggs (EggLaying.h)
    std::unique_ptr<CaptiveSystem> captives_;    // who is held, and by what (Captives.h)
    std::unique_ptr<TownLife> townLife_;         // what their people are seen doing (TownLife.h)
    std::unique_ptr<TownBrain> towns_;           // towns on this map (SimTowns.cpp); null without any
    std::unique_ptr<TownChildren> children_;     // the big city's, no pawns; null on every other map
    std::unique_ptr<CityDamage> cityDamage_;
    std::unique_ptr<CityLife> cityLife_;
    std::unique_ptr<ArenaSystem> arena_;         // the big city's bouts, beside trade (its fighters are a visit)
    std::unique_ptr<LandingSystem> landing_;     // shuttles and the landing zone, beside trade
    std::unique_ptr<AircraftSystem> aircraft_;   // the gunship and the riding drone, after combat_
    std::unique_ptr<RidingSystem> riding_;       // after aircraft_ and animals_
    std::unique_ptr<MountCallSystem> mountCalls_;  // after riding_ (mount-calls.md)
    std::vector<uint32_t> mountsGone_;             // this step: those to be put away
    std::unique_ptr<ThrowSystem> thrown_;        // after aircraft_ and riding_ (thrown-bodies.md)
    std::unique_ptr<FlungSystem> flung_;         // after thrown_ and topple_ (abilities.md)
    std::unique_ptr<AbilitySystem> abilities_;   // after flung_
    std::unique_ptr<FrostSystem> frost_;         // after flung_ and fire_
    std::unique_ptr<FrostNovaSystem> nova_;      // after fire_ (abilities.md "Frost nova")
    std::unique_ptr<BlizzardSystem> blizzards_;  // after fire_ (abilities.md "Blizzard")
    std::unique_ptr<RootSystem> roots_;          // after fire_ (abilities.md "Entangling roots")
    std::unique_ptr<CycloneSystem> cyclones_;    // after flung_, thrown_ and disasters_ (cyclone.md)
    std::unique_ptr<VolcanoSystem> volcano_;     // after fire_, floors_ and disasters_ (volcano.md)
    TimeStopState timeStop_;
    std::vector<HitHold> hitHolds_;
    std::vector<Event> heldEvents_;  // what happened while time stood still, for whoever minds events, once it runs
    std::unique_ptr<PortalSystem> portals_;      // after spells_, levitate_, flood_ (abilities.md "Dimensional door")
    std::unique_ptr<GravitySystem> gravity_;     // after cyclones_ (abilities.md "Singularity")
    std::unique_ptr<SurgeSystem> surge_;         // after cyclones_ (abilities.md "Shockwave")
    std::unique_ptr<WaveSystem> waves_;          // after cyclones_ (abilities.md "Crushing wave")
    std::unique_ptr<MeteorSystem> meteors_;      // after flung_, thrown_, fire_ and roofCollapse_ (abilities.md "Meteor")
    std::unique_ptr<SpellSystem> spells_;        // after abilities_, fire_ and frost_
    std::unique_ptr<DreadSystem> dread_;         // after spells_ (abilities.md "Psychic scream")
    std::unique_ptr<FlightSystem> flight_;       // after thrown_ (flight.md)
    std::unique_ptr<GazeSystem> gaze_;           // after frost_ and thrown_ (onlooker.md)
    std::unique_ptr<WallRunSystem> walls_;       // after thrown_ and parkour_ (wall-running.md)
    std::unique_ptr<GlideSystem> glide_;         // after flight_ (gliders.md)
    std::unique_ptr<Spares> spares_;              // whom and what spells leave alone (abilities.md)
    std::unique_ptr<AbilityTuning> abilityTuning_;  // what the master menu changed (ability-tuning.md)
    std::unique_ptr<PushSystem> push_;           // after flung_ and melee_ (pushing.md)
    std::unique_ptr<MartialSystem> martial_;     // after push_, abilities_ and parkour_ (martial-arts.md)
    void setUpPortals();  // SimPortals.cpp
    void setUpMartial();
    void guardStep();          // SimGuard.cpp: the AI's guards
    void guardAll(bool on);    // every person who fights knows how to
    void tuneAbilities(const std::vector<AbilityTune>& set);
    std::unique_ptr<LevitateSystem> levitate_;   // after abilities_ and spells_ (abilities.md "Flight")
    std::unique_ptr<GlideWay> glideWay_;
    std::unique_ptr<AirdropSystem> airdrop_;     // paratroopers (gliders.md section 5)
    std::unique_ptr<WorkFlights> workFlights_;   // after aircraft_ and jobs_ (sky-rocks.md)
    std::unique_ptr<NestSystem> nests_;          // after flight_ (harpies.md)
    std::unique_ptr<CustomsSystem> customs_;     // customs.md
    std::unique_ptr<CallerSystem> caller_;       // party-line.md
    std::unique_ptr<AirTraffic> airTraffic_;     // who sets down where (air-traffic.md)
    std::unique_ptr<StarPortSystem> starPorts_;  // landing pads, and machines made and mended at their bench
    std::unique_ptr<Wires> wires_;      // hanging power wires (docs/design/power-wires.md)
    std::unique_ptr<FishingSystem> fishing_;
    std::unique_ptr<BoatSystem> boats_;
    std::unique_ptr<OilSystem> oil_;    // docs/design/oil.md
    std::unique_ptr<PoolSystem> swimPools_;  // docs/design/pools.md
    std::unique_ptr<Burials> burials_;  // graves in full (docs/design/burials.md)
    std::unique_ptr<BinderSystem> binders_;   // docs/design/binders.md
    std::unique_ptr<SpecialWork> special_;    // its jobs, and resonance items
    std::unique_ptr<Facilities> facilities_;  // graves, pods, the machine workshop (docs/design/facilities.md)
    std::unique_ptr<QuestSystem> quests_;        // after the raids
    std::unique_ptr<ShipSystem> ship_;           // after the raids
    std::unique_ptr<StarshipSystem> starship_;   // after the raids and the star ports
    Sim* starshipHome_ = nullptr;  // on another map: the colony's sim, which keeps the ship
    uint64_t starshipVolleys_ = 0;
    std::unique_ptr<CaravanSystem> caravans_;    // after the job system
    std::unique_ptr<TransportPodSystem> pods_;   // after the job system
    std::unique_ptr<Husbandry> husbandry_;  // after animals_ and the job system
    std::unique_ptr<Breeding> breeding_;    // after husbandry_
    std::unique_ptr<Gas> gas_;              // smoke and tox gas (docs/design/gas.md)
    std::unique_ptr<Flood> flood_;          // moving water (docs/design/flood.md); the map points at it
    std::unique_ptr<Fire> fire_;            // after the weather, temperature, rooms, floors, filth, plants and health
    std::unique_ptr<MentalBreakSystem> mentalBreaks_;  // after the job and fighter systems
    std::unique_ptr<InspirationSystem> inspirations_;  // after the mood system
    std::vector<std::string> setupErrors_;
    std::vector<std::pair<uint64_t, Command>> pending_;  // id, command
    uint64_t submitted_ = 0;
    std::vector<LoggedCommand> commandLog_;
    std::vector<Event> events_;
    struct PendingWreck {
        DefId def;
        DefId stuff;
        CellRect rect;
        bool finished = true;
        bool lookOnly = false;  // deconstructed: only the falling pieces, no rubble or leftovers (its refund drops)
        Event event;  // the BuildingWrecked, sent with the rubble so it reaches Unreal with that step's events
    };
    std::vector<PendingWreck> wrecks_;  // empty between steps (settleWrecks), so not saved
    std::vector<Checkpoint> checkpoints_;
    std::unique_ptr<MeleeSystem> melee_;  // after the fighters, which hold a pointer to it
    std::unique_ptr<ParkourSystem> parkour_;  // after melee_ (stamina)
    std::unique_ptr<FallRule> falls_;
    std::unique_ptr<ToppleSystem> topple_;    // knock-overs, after things_ and power_
    std::unique_ptr<CoverTaker> coverTaker_;  // taking cover (take-cover.md)
    std::unique_ptr<Executions> executions_;    // putting downed enemies to death (executions.md)
    std::unique_ptr<PawnCarrier> pawnCarrier_;  // lugging a downed pawn by hand (pawn-carry.md)
    std::unique_ptr<DefenseSystem> defense_;  // after the fighters, which hold a pointer to it
    std::unique_ptr<ArtillerySystem> artillery_;
    std::unique_ptr<FieldCare> fieldCare_;    // after the raids, the fighters and the jobs, which hold a pointer to it
    std::unique_ptr<NarratorSystem> narrator_;  // after raids_
    std::unique_ptr<LootSystem> loot_;          // after the narrator, whose cargo pod it carries out
    std::unique_ptr<LairSystem> lair_;          // after loot_ and monsters_
    std::unique_ptr<DisasterSystem> disasters_;  // T3, after the narrator and everything it touches
    std::unique_ptr<NatureEvents> nature_;      // after narrator_ (T2)
    std::unique_ptr<LetterSystem> letters_;     // letters for what the narrator didn't start (letters.md)
    std::unique_ptr<SocialSystem> social_;    // after the mood, melee and job systems it uses
    std::unique_ptr<AttendantSystem> attendants_;  // after the social system
    std::unique_ptr<ResonanceSystem> resonance_;  // after the fighters and the job system it holds
    std::unique_ptr<PatchSystem> patches_;        // after the fighters (body health part B)
    std::unique_ptr<CityGround> city_;          // the big city's ground, on the map of its tile only
    std::map<uint32_t, int64_t> trainPeopled_;  // trains (their craft) that have their passengers, and until which step no more come
    std::map<uint32_t, int> trainStood_;        // the tile it last stood on with them: some get off, once a stop
    std::vector<int> trainAhead_;               // tiles whose maps are made for passengers on their way there
    std::unique_ptr<TrainSystem> trains_;       // null without a railway
    std::unique_ptr<RoadTraffic> traffic_;        // people on the roads (road-traffic.md); after convoys_ in use, before it here
    std::unique_ptr<ConvoySystem> convoys_;     // after everything it moves: trade, riding, aircraft, trains
    std::unique_ptr<ShipDeck> shipDeck_;        // the imperial ship's inside, on the map of its tile only
    std::unique_ptr<OuterLand> outerLand_;      // the land past the edge (outland.md); null on small and flat maps
    std::unique_ptr<OutlandSystem> outland_;    // colonists walked out past the edge and back
    std::unique_ptr<TravelSystem> travel_;    // after nearly everything: it asks the others about threats
    std::unique_ptr<TravellerSystem> travellers_;
    std::unique_ptr<NewcomerSystem> newcomers_;
    std::unique_ptr<GatheringSystem> gatherings_;
    std::unique_ptr<ErrandSystem> errands_;   // quests that use the world, after everything they touch
    std::unique_ptr<ClusterSystem> clusters_;  // Remnant clusters, after everything they are built with
    std::unique_ptr<SiteSystem> sites_;       // places to explore, after everything they are built with
    std::vector<OtherMap> otherMaps_;         // W5, by the order they were made
    // Joined tiles nobody is near, by tile, and those still being packed (finishPacking moves them over).
    mutable std::vector<SleepingMap> sleeping_;
    mutable std::vector<std::unique_ptr<JoinedPacking>> packing_;
    std::shared_ptr<TalkStaging> talkStaging_;  // null until the first; not state
    std::vector<std::unique_ptr<JoinedPending>> makingMaps_;  // being made ahead; not state
    std::vector<int> held_;  // holdJoinedMap
    std::function<void(int, const Sim&)> madeAhead_;  // setMadeAhead
    std::vector<JoinedChase> chases_;
    std::vector<Projectile> strays_;  // shots off this map's edge in this step, for the tile there
    uint64_t freshPrint_ = 0;  // on a joined tile with nothing on it: joinedPrint when it was made. 0: always kept
    JoinedStats joinedStats_;
    std::vector<ShuttleTrip> shuttleTrips_;
    const Sim* home_ = nullptr;               // on another map: the colony's own sim, which outlives it (shareThreat)
    AssaultState assault_;          // on a settlement's map (Assault.cpp)
    std::vector<int> razedTiles_;   // settlements the colony took, by tile (sorted)
    GodModeState godMode_;
    DevOptions dev_;
    FastTravelState fastTravel_;      // the colony's sim only
    FastTravelRules fastTravelRules_;
    SaveKeeper saveKeeper_;
    struct SavePoint {  // a checkpoint that is due; none of this is saved
        std::string text;
        uint32_t quest = 0;
        int step = -1;     // the step it has to come before, -1: any time soon
        int64_t at = 0;    // sim step
    };
    std::vector<SavePoint> savePointsDue_;
    std::vector<std::pair<uint32_t, int>> savePointsKept_;  // quest, step: kept since somebody came near
    bool savePointsSeen_ = false;
    DevEventState devEvents_;  // docs/design/dev-events.md
};

}  // namespace colony
