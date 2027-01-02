#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/SpawnWish.h"
#include "ColonySim/ThreatMap.h"
#include "ColonySim/Troops.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

struct Position;

class AirdropSystem;
class LandingSystem;
struct Shuttle;
class ArtillerySystem;
class CombatSystem;
class CommanderSystem;
class Construction;
class DefDatabase;
class FuelSystem;
class FighterSystem;
class HealthSystem;
class JobSystem;
class Map;
class Rng;
class Rooms;
class RoomStats;
class StateHasher;
class Things;
class ThrowSystem;
struct GameTime;

// Raids and the colony's defense (task F6). See docs/design/raids.md.
//
// A raid is a squad of another faction's pawns, bought with RimWorld's raid points, that walks in
// at a map edge and goes for the colony (RimWorld's "assault colony" plan). Its fighters use the F4
// and F5 fighter AI; the squad decides as a whole whether to advance, hold, fall back or rout, and
// routed raiders run off the map. The colony answers with the alarm: when a colonist spots an enemy
// (or the player sounds it), every colonist does what its defense role says.
//
// Unreal reads `alarm`, `squads`, `defenseRole` and the fighter fields from the snapshot and sends StartRaidCommand,
// SoundAlarmCommand, SetDefenseRoleCommand and MarkShelterCommand; only the Defence window (DefensePanelSubsystem.cpp)
// includes this header, for checkRole, checkShelter and the plans.

// What a colonist does when the alarm sounds (game design doc, "Defense plans replace drafting").
enum class DefenseRole : uint8_t {
    Defender,     // takes cover on the side the threat comes from, or holds its defense spot
    Shelter,      // goes to the shelter room and stays there
    KeepWorking,  // works on, unless an enemy comes within keepWorkingRadius; then it defends itself
    // F10 (docs/design/field-care.md): FieldCare gives these their duty.
    Medic,        // waits behind the line; tends and rescues the downed it can reach without coming under fire
    Firefighter,  // waits behind the line; puts out fires in the home area once it is safe to go to them
};

// A colonist's defense plan, on the pawn. A colonist without one is a Defender with no spot.
struct DefensePlan {
    DefenseRole role = DefenseRole::Defender;
    bool hasSpot = false;  // a Defender holds this cell (within spotLeash) instead of picking its own line
    CellPos spot;
};

// How a raid comes and what it is after (F12, docs/design/raid-strategies.md).
enum class RaidStrategy : uint8_t {
    Assault,    // walks in at an edge and goes for the colony (F6)
    Sappers,    // walks in; when walls shut the colony off, digs through the nearest wall on the way
    DropPods,   // lands in pods round the colony, inside its walls if need be
    Thieves,    // walks in, grabs the most valuable loose items and runs for the edge with them
    Kidnappers, // walks in, fights, and carries off colonists who go down
    Siege,      // walks in, digs in out of reach, builds mortars and sandbags, shells the colony, then assaults
    // What the factions come for (docs/design/factions.md).
    Saboteurs,  // fights its way to one building, blows it up and leaves
    Abductors,  // creeps in unseen, beats people down, carries a few off and leaves
    Frenzy,     // kills and eats: never holds, falls back, gives up or runs
    Scouts,     // two or three who look at the colony from afar and go home to tell. As a PendingRaid's strategy: choose when it comes
};
inline constexpr int kRaidStrategyCount = 10;

// What a raid with a goal of its own has done about it (Squad::mission, saved with the squad).
enum class MissionStage : uint8_t {
    Go,     // on the way: creeping (Abductors), to the first lookout (Scouts), to the building (Saboteurs)
    Act,    // at it: striking, the charge laid
    Done,   // got what it came for: it leaves
};
struct RaidMission {
    MissionStage stage = MissionStage::Go;
    bool hidden = false;          // nobody has noticed it yet: no alarm, no word to the player
    Entity thing = kNoEntity;     // Saboteurs: the building
    CellPos cell;                 // where it is done from: beside the building, the lookout
    std::string def;              // the building's Things defName, for the words
    float want = 0.0f;            // Thieves: the silver value that is enough; Abductors: how many people
    float got = 0.0f;
    int64_t at = 0;               // Saboteurs: the charge goes off; Scouts: they move on (game second, 0 none)
    int stops = 0;                // Scouts: lookouts behind them
};

// How far a siege has got (docs/design/sieges.md).
enum class SiegeStage : uint8_t {
    March,    // walking to the camp spot
    Build,    // its first shells have dropped in; builders put up the mortars and the sandbags
    Shell,    // the mortars are up and manned: shelling the colony while the builders finish the sandbags
    Assault,  // out of shells, too many lost, no mortar left or on too long: an ordinary assault from now on
};

// One thing a siege camp builds: a mortar or a sandbag. Built through Construction when its work is done.
struct SiegeBuild {
    std::string def;           // Things defName
    std::string stuff;         // its stuff's defName, empty for none
    CellPos origin;
    Rot4 rotation = Rot4::North;
    float workLeft = 0.0f;     // game seconds of work at speed 1
    bool done = false;         // built, or given up because it can't stand there any more
    Entity built = kNoEntity;  // the finished building while it stands
};

// A siege squad's camp (raids section 3). Meaningful only for RaidStrategy::Siege.
struct Siege {
    SiegeStage stage = SiegeStage::March;
    CellPos camp;                    // the camp's middle
    int64_t endsAt = 0;              // it assaults at this game second whatever else happens
    int resupplies = 0;              // shell drops after the first
    std::vector<SiegeBuild> builds;  // the mortars first, then the sandbags
};

// On every pawn a raid brought: its squad and pawn kind (PawnKinds defName).
struct Raider {
    uint32_t squad = 0;
    std::string kind;
    // F12 (raids section 2): what it is going for, and what it is carrying off. `loot` is a stolen item
    // (the pawn also has Carrying) or a kidnapped pawn (which has Kidnapped and follows it).
    Entity goalThing = kNoEntity;
    Entity loot = kNoEntity;
    bool sparesDowned = false;  // kidnappers don't shoot the downed: they come to carry them off
    bool cornered = false;      // routed but walled in or caught: it fights to the death and never runs again (real-time-combat.md)
    bool frenzied = false;      // Frenzy: never falls back, whatever is in front of it
    int64_t busySince = 0;      // Frenzy: at a body since this game second, 0 for not
};

// On a colonist a kidnapper carries off: its position follows `by` until it is put down or leaves the map.
// Rescue and capture jobs leave a kidnapped pawn alone.
struct Kidnapped {
    Entity by = kNoEntity;
};
// Whom of another side `pawn` is carrying off now, on foot or in its feet on the wing; kNoEntity: nobody.
COLONY_API Entity captiveOf(const entt::registry& reg, Entity pawn);

// How a squad feels about the fight (architecture.md, "Morale and squads").
enum class SquadState : uint8_t {
    Advance,   // stronger: goes for the colony and closes in
    Hold,      // about even: stays in cover and trades shots
    FallBack,  // weaker: every member falls back
    Rout,      // lost too many, or gave up: runs off the map
};

struct Squad {
    uint32_t id = 0;
    std::string faction;    // Factions defName
    FactionId side = 0;     // its pawns' Faction id
    float points = 0.0f;    // the raid points it was bought with
    int started = 0;        // pawns it arrived with
    int64_t arrivedAt = 0;  // game second
    int64_t giveUpAt = 0;   // it leaves at this game second if it hasn't routed before
    SquadState state = SquadState::Advance;
    RaidStrategy strategy = RaidStrategy::Assault;  // F12 (raids section 2)
    bool hasBreach = false;  // Sappers: the wall they are digging through, and the cell they dig from
    CellPos breach;
    CellPos breachFrom;
    Siege siege;             // a siege's camp (RaidStrategy::Siege, raids section 3)
    bool gaveUp = false;    // routed because time ran out rather than losses
    CellPos entry;          // where it walked in
    bool hasTarget = false;  // the cell it goes for: the colonist nearest to it
    CellPos target;
    int64_t nextThink = 0;
    std::vector<Entity> members;  // in id order; the dead and those that left are dropped
    int aboard = 0;         // of `started`, those still in landers on their way down (Landing.h, raids section 5)
    RaidMission mission;    // what it came for, when that isn't just the fight (docs/design/factions.md)
    float nerve = -1.0f;    // share lost at which it runs (TroopSpec::nerve), below 0: the rules'
    bool standDown = false;  // its fight is over: AllySystem gives its people their orders. Set again by it after a load, so not saved here
};

// A raid that waits for an hour of the day (a night attack), started with the command's strategy then.
struct PendingRaid {
    std::string faction;
    float points = 0.0f;
    int edge = -1;
    RaidStrategy strategy = RaidStrategy::Assault;
    int64_t at = 0;  // game second
};

// Everything a raid and the alarm keep between steps; saved as a whole (Save.cpp).
struct RaidState {
    std::vector<PendingRaid> pending;   // in the order they were asked for (F12, raids section 2)
    std::vector<std::string> factions;  // Factions defNames; faction id = index + 2 (1 is the player)
    std::vector<Squad> squads;          // in id order
    uint32_t nextSquad = 1;
    bool alarm = false;
    bool manual = false;      // the player sounded it: only the player stops it
    bool suppressed = false;  // the player stopped it while enemies were about: no automatic alarm until they are gone
    bool hasThreat = false;   // where the spotted enemies were, on average
    float threatX = 0.0f;
    float threatY = 0.0f;
    int64_t threatSeenAt = 0;
    bool hasHome = false;     // the colony's middle when the alarm sounded: the defense line is drawn from it
    float homeX = 0.0f;
    float homeY = 0.0f;
    bool hasShelter = false;  // the player's shelter room, by a cell in it
    CellPos shelter;
    int64_t nextAlarmThink = 0;
    // Adaptation (wiki "Raid points"): the days the colony has adapted, and the colonists it keeps
    // an eye on to see who goes down or dies (section `raids` 2).
    struct AdaptPawn {
        Entity pawn = entt::null;
        bool downed = false;
    };
    float adaptDays = 0.0f;
    int64_t nextAdaptGrowth = 0;  // game second of the next 12-hour growth step
    std::vector<AdaptPawn> adaptPawns;  // in id order
};

// `edge` for a raid that comes by its faction's landers (Factions `landers.raid`).
inline constexpr int kRaidByLander = -2;
// ...and for one that jumps out of its faction's craft high overhead (Factions `paradrop`, gliders.md section 5).
inline constexpr int kRaidByDrop = -3;

// The numbers (RaidRules in data/defs/Rules/RaidRules.json).
struct RaidRules {
    struct Point {
        float x, y;
    };
    // sneed's rule (docs/design/difficulty.md): the base always counts in full (one raider who is no better armed than
    // the colony's own people), then come a share of what the main character's level adds and a share of what the
    // colony's people and wealth add, and all of it grows a little every day.
    float base = 10.0f;               // the difficulty of one such enemy
    float perLevel = 1.0f;            // added by every level above the first
    float perDay = 0.01f;             // of the whole, for every day passed; not compounding
    float questLevelShare = 2.0f / 3.0f;  // the level's part in quests; the colony's part is the rest
    float eventLevelShare = 1.0f / 3.0f;  // the same in events that come by themselves
    float perPerson = 6.8f;           // difficulty of one of your people at a wealth of 10,000 a head
    float mechFighterPower = 60.0f;   // so much combatPower of the colony's mechs counts as one of its people
    std::vector<Point> wealthPerHead{{0, 0.4f}, {2500, 0.5f}, {6000, 0.85f}, {10000, 1.0f}, {20000, 1.15f}, {50000, 1.4f}, {150000, 1.8f}};
    std::vector<Point> gearCost{{0, 40}, {300, 45}, {650, 55}, {1000, 65}, {1750, 85}, {5000, 140}, {12000, 200}};  // raid points of an enemy as well equipped as your people, by the market value one of them wears and carries
    float plansMinPoints = 90.0f;     // smaller raids just attack: no thieving, kidnapping or digging
    float cleverAtPoints = 600.0f;    // at this many points sappers, drop pods and sieges come at their usual weights; bigger raids try them more
    float buildingWealthFactor = 0.5f;
    float threatScale = 1.0f;
    // Adaptation: AdaptDays go up every `adaptGrowthHours` by the step list's value for where they
    // are (halved: the wiki's table is per day; never above 0 before `adaptGraceDays`), and down by
    // the curves when a colonist dies or goes down (by colonists); the factor is the curve of
    // AdaptDays, blended with 1 by the difficulty's adaptationImpact.
    std::vector<Point> adaptGrowth{{-60, 3}, {0, 1}, {60, 0.5f}, {120, 0.25f}};  // from AdaptDays: added per day
    std::vector<Point> adaptFactor{{-30, 0.4f}, {0, 0.8f}, {30, 1.0f}, {60, 1.2f}, {120, 1.6f}, {180, 2.0f}};
    std::vector<Point> adaptDeath{{0, 30}, {11, 30}, {20, 20}};
    std::vector<Point> adaptDowned{{1, 8}, {2, 6}, {3, 6}, {11, 5}, {20, 3.5f}};
    float adaptMin = -60.0f;
    float adaptMax = 100.0f;
    float adaptGraceDays = 30.0f;
    float adaptGrowthHours = 12.0f;
    float minPoints = 35.0f;
    float maxPoints = 10000.0f;
    // When a squad routs or gives up.
    float fleeLostFraction = 0.5f;  // share of its pawns downed, dead or gone
    bool underFireResponds = true;  // a working colonist hurt by an enemy drops its job and fights from cover, or runs (phase 3)
    bool fightWhenCaught = true;    // a routed raider turns and fights to the death when walled in or hurt by an enemy this close:
    float caughtRange = 4.0f;       // ...(ours, real-time-combat.md)
    float giveUpHoursMin = 10.4f;   // RimWorld's 26,000 to 38,000 ticks
    float giveUpHoursMax = 15.2f;
    // Ours.
    int squadThinkEvery = 30;      // game seconds between a squad's morale checks (one real second)
    float advanceRatio = 1.0f;     // own strength / known enemy strength at least this: advance
    float holdRatio = 0.5f;        // at least this: hold; below: fall back
    float hysteresis = 0.25f;      // share the ratios move by in favour of the state the squad is in
    float retargetDistance = 8.0f; // the squad's target moves only when the nearest colonist is this far from it
    int edgeDepth = 2;             // cells in from the map edge a raid walks in at
    int alarmThinkEvery = 15;      // game seconds between alarm checks
    float alarmUnseenHours = 2.0f;  // an alarm nobody sounded by hand ends when no enemy has been seen for this long
    float sightRange = 60.0f;      // a colonist spots an enemy this close with a line of sight
    float keepWorkingRadius = 20.0f;
    float defenseLine = 15.0f;     // a Defender with no spot holds this far from home toward the threat
    float defenderLeash = 10.0f;   // and picks cover this close to that point
    float spotLeash = 3.0f;        // a Defender with a spot, this close to it
    float lineMoves = 6.0f;        // the line moves when the threat has moved it this far
    int shelterSearch = 4000;      // cells searched for an indoor cell when no shelter is marked
    float shelterFlee = 25.0f;     // no indoor cell: this far from the threat instead
    float shelterDanger = 20.0f;   // a shelter cell is at least this far from an enemy and a brood mound (ours)
    // F12 (all ours): which strategy a raid picks when the caller doesn't say, and how each one works.
    float weightAssault = 60.0f;
    float weightSappers = 12.0f;   // times blockedBoost when walls shut the colony off from every edge
    float weightDropPods = 14.0f;
    float weightThieves = 8.0f;
    float weightKidnappers = 6.0f;
    float blockedBoost = 8.0f;
    float dropPodsMinPoints = 120.0f;  // smaller raids walk
    // A colonist whose food falls under this (NeedRules food.ravenousBelow) leaves the alarm's call to eat, and comes
    // back once fed (C25: an infestation kept the alarm on for days and colonists starved at their posts).
    float alarmEatBelow = 0.125f;
    // One with no rest left leaves it to sleep, until it has this much again (ours).
    float alarmSleepBelow = 0.001f;
    float alarmSleptEnough = 0.3f;
    float dropMinDistance = 8.0f;      // pods land this far from the target...
    float dropMaxDistance = 24.0f;     // ...to this far
    float sapDamage = 4.0f;            // hit points a digging raider takes off its wall each second
    float sapReach = 2.2f;             // metres from the wall's cell middle a raider digs from
    int sapSearch = 60000;             // cells searched for the wall to dig through
    float grabReach = 1.6f;            // metres from the loot or the downed colonist a raider can lift it
    float stealMass = 40.0f;           // kilograms of items a thief carries off
    float kidnapRange = 90.0f;         // a kidnapper goes for downed colonists this close
    float rescueRange = 45.0f;         // armed colonists this close to one being carried off drop what they do and go after them
    float seizeRange = 12.0f;          // and stops fighting to lift one this close
    // Sieges (docs/design/sieges.md). The unverified ones are recalled RimWorld numbers, the rest ours.
    float weightSiege = 8.0f;
    float siegeMinPoints = 300.0f;     // smaller raids don't dig in
    float campDistanceMax = 70.0f;     // the camp is this far from the colony at most...
    float campDistanceMin = 35.0f;     // ...and at least (outside the mortar's 29.9 m minimum range)
    float campArrive = 8.0f;           // metres from the camp's middle at which the squad has got there
    float campLeash = 10.0f;           // the guards stay this close to it
    float campDefend = 30.0f;          // an enemy this close to the camp calls the builders to fight
    float campSupplies = 12.0f;        // shells lying this close to the camp's middle are its supplies
    float builderShare = 0.4f;         // of the able members build (unverified: RimWorld 0.25 to 0.4)
    float buildReach = 2.0f;           // metres from what it builds a builder works from
    float pointsPerMortar = 60.0f;     // mortars: points / this, rounded, 1 to mortarsMax (unverified)
    int mortarsMax = 2;
    int coverLinesMin = 2;             // lines of sandbags (unverified)
    int coverLinesMax = 4;
    int coverLengthMin = 2;            // sandbags in a line (unverified)
    int coverLengthMax = 7;
    int shellsPerMortar = 5;           // shells in the first drop, per mortar (unverified)
    int resupplyAt = 4;                // another drop when the camp has fewer shells than this (unverified)
    int resupplyShells = 10;           // shells in it (unverified)
    int resupplyMax = 3;               // drops after the first: then the supplies run out
    // What the factions come for (docs/design/factions.md); all ours.
    float coverShare = 0.35f;          // Thieves of four and more: this share fights while the rest carry
    float haulPerPoint = 1.6f;         // silver worth of goods per raid point that is enough for them
    float chargeReach = 2.2f;          // metres from the building's edge at which a charge can be laid
    float chargeSeconds = 12.0f;       // from laid to going off, in real seconds at 1x (30 game seconds each), as the ones below
    float chargeRadius = 3.9f;
    float chargeDamage = 60.0f;
    std::vector<std::pair<std::string, float>> sabotage;  // Things defName (or its beginning) and how much it is wanted
    float hiddenSight = 20.0f;         // a hidden raider is noticed this close by night, with a line of sight...
    float hiddenSightDay = 34.0f;      // ...and by day
    float strikeRange = 16.0f;         // Abductors strike this close to somebody
    float takeShare = 0.25f;           // people per abductor who came that is enough (at least one)
    float eatRange = 25.0f;            // a frenzied raider with nobody to fight goes for a body this close
    float eatSeconds = 40.0f;          // at a body
    float preyAlone = 10.0f;           // metres of extra walk a frenzied raid takes for each friend its prey is without
    int scoutCount = 2;
    float scoutMinPoints = 350.0f;     // smaller raids just come
    float scoutStaleDays = 6.0f;       // what was seen longer ago than this is looked at again
    float scoutDistance = 52.0f;       // their lookouts are this far from the colony's middle
    float scoutLookSeconds = 40.0f;    // at each lookout
    int scoutStops = 3;
    float scoutWaitHoursMin = 5.0f;    // the raid comes this long after them
    float scoutWaitHoursMax = 14.0f;
    float scoutChance = 0.7f;
    float siegeAssaultLost = 0.4f;     // share of its pawns lost that sends it in (unverified)
    float siegeDays = 2.0f;            // it assaults after this long whatever else happens ("a few days")
    std::string siegeMortar = "Turret_Mortar";
    std::string siegeCover = "Sandbags";
    std::string siegeCoverStuff = "Cloth";
    std::string siegeShell = "Shell_HighExplosive";
};

class COLONY_API RaidSystem {
public:
    // The colony's middle, as the alarm takes it for "home": the mean position of the colony's buildings (not ruins,
    // geysers or brood mounds), else of its colonists. False when there are neither.
    bool colonyMiddle(float& x, float& y) const;
    RaidSystem(Things& things, Map& map, Rooms& rooms, CombatSystem& combat, HealthSystem& health, JobSystem& jobs,
               FighterSystem& fighters, const DefDatabase& defs, const GameTime& time, Rng& rng);
    ~RaidSystem();
    RaidSystem(const RaidSystem&) = delete;
    RaidSystem& operator=(const RaidSystem&) = delete;

    const RaidRules& rules() const { return rules_; }
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Developer option "Nobody turns hostile" (docs/design/dev-travel.md).
    void setPeace(bool on) { peace_ = on; }
    // What the developer menu asked of the event being made right now, or null (SpawnWish.h). The caller keeps it alive.
    void setWish(const SpawnWish* wish) { wish_ = wish; }
    const SpawnWish* wish() const { return wish_; }
    // The squads are off the map's books at once, with whatever raid was still to come for them (their pawns are the caller's).
    void dropSquads(const std::vector<uint32_t>& ids);
    void dropPending() { state_.pending.clear(); }
    // It lets go of what it stole or whom it carries off, where it stands.
    void dropLoot(Entity pawn);
    // It is gone from the game with all it wears and carries.
    void removeForGood(Entity pawn);
    // What a siege needs to build its camp, man its mortars and load them (null: sieges can't start).
    void setSiegeParts(Construction* construction, ArtillerySystem* artillery, FuelSystem* fuel) {
        construction_ = construction;
        artillery_ = artillery;
        fuel_ = fuel;
    }
    // Big raids fight under a commander (Commander.h), which gives their pawns their orders (null: none do).
    void setCommander(CommanderSystem* commander) { commander_ = commander; }
    // The raid pulls out: it gives up at its next look, whatever time it had left.
    void withdraw(uint32_t squad);
    // The player's allies (Allies.h). Standing down: the squad gets no more orders here until it is told to go or fight on.
    void standDown(uint32_t squad, bool on);
    // `pawn` lifts its downed comrade and carries it off the map.
    void carryOff(Entity pawn, Entity comrade);
    // People of `faction` whose squad is gone walk off the map together. The new squad's id.
    uint32_t homeSquad(const std::string& faction, const std::vector<Entity>& pawns);
    // Gives a new raider its looks (Sim::giveLooks): pawn, seed, female.
    // `lineage` is the pawn kind's own (PawnKinds `lineage`); empty: whatever the people of these parts are.
    void setLooksMaker(std::function<void(Entity, uint64_t seed, bool female, const std::string& lineage)> maker) { looks_ = std::move(maker); }
    // Dresses a new raider for the weather once it has its kind's clothes on (Sim::dressForCold).
    void setColdDresser(std::function<void(Entity)> dresser) { coldDresser_ = std::move(dresser); }
    // Cells nobody runs to for shelter, whatever roof they have (SiteSystem::unsafe).
    void setUnsafe(std::function<bool(CellPos)> unsafe) { unsafe_ = std::move(unsafe); }
    // Whether an able enemy or a brood mound is within `radius` of a point (what shelterDangers counts, worked out once a
    // step; what is down in the insect lair is no danger to who stands on the ground above it). forgetDangers: the sim calls it at the start of every step, so a look between steps can't change one.
    bool dangerNear(const Position& at, float radius);
    // The same for a place away from home: further than `sightRange` from the middle of the colony (known since its first alarm).
    bool farFromHomeInDanger(const Position& at, float radius);
    void forgetDangers() { dangersKnown_ = false; }
    // Riding (riding.md): puts some of a new assault's raiders on mounts (raiders, faction, points, squad), and takes what a
    // raider rides off the map with it.
    // Something is under way at home, so a raid that waits for its hour or its scouts goes on waiting (Sim::homeBusy).
    void setBusy(std::function<bool()> busy) { busy_ = std::move(busy); }
    // One is on its way: scouts are out, or it waits for the night. Nothing else happens until it has come.
    bool raidDue(int64_t within) const;
    void setMounts(std::function<void(const std::vector<Entity>&, const std::string&, float, uint32_t)> mounts) { mounts_ = std::move(mounts); }
    void setLeaves(std::function<void(Entity)> leaves) { leaves_ = std::move(leaves); }
    // A kidnapper has hold of its captive (one with wings takes them up in its feet: flight.md).
    void setLifter(std::function<void(Entity, Entity)> lifter) { lifter_ = std::move(lifter); }
    // Whom one with wings has snatched up in the fight: kNoEntity for nobody (flight.md).
    void setSnatched(std::function<Entity(Entity)> snatched) { snatched_ = std::move(snatched); }
    // Whether it has wings of its own: then no wall and no gap in the ground stops it.
    void setWings(std::function<bool(Entity)> wings) { wings_ = std::move(wings); }
    // A people that lives on this map (Nests.h): where its raid nearest `from` sets out from and goes home to, and what it does
    // there with whom it carried off (false: that one is gone for good).
    void setHomes(std::function<bool(const std::string& faction, CellPos from, CellPos& home)> homes,
                  std::function<bool(const std::string& faction, CellPos home, Entity captive)> keeper) {
        homes_ = std::move(homes);
        keeper_ = std::move(keeper);
    }
    // Those who keep whom they carried off somewhere else (Caller.h): true when they have taken the captive over.
    void setTaker(std::function<bool(const std::string& faction, Entity captive)> taker) { taker_ = std::move(taker); }
    // A monster that keeps whom it grabs (def `grab.keep`, Thrown.h) has them aboard: it makes for the nearest way out with
    // them. False for those nobody may take (the protagonist); what is left of the raid goes on without it.
    void setThrown(ThrowSystem* thrown) { thrown_ = thrown; }
    bool takeAboard(Entity beast, Entity prey);
    // Sends one of no squad home: on its own feet to the nearest place at the map's edge it can reach. False: no way out.
    bool goHome(Entity pawn);
    // One of `faction` of this PawnKinds def, armed and dressed as its raiders are, in no squad. Not a fighter yet.
    Entity makeKeeper(const std::string& faction, const std::string& kind, CellPos cell);
    // Places nobody runs for shelter to, and leaves at once: far too hot for that pawn, like a burning house.
    void setTooHot(std::function<bool(Entity, CellPos)> tooHot) { tooHot_ = std::move(tooHot); }
    // The scenario's trait-point pool (-1: backstories): people made here follow it, all points spent.
    void setTraitPoints(int points) { traitPoints_ = points; }
    // A bullet or blow hurt `victim` (CombatSystem's hurt hook): a routed raider caught by its attacker fights back.
    void hurt(Entity victim, Entity attacker);
    // Colonists hurt by an enemy this step take cover and fight back, or run (real-time-combat.md phase 3). Sim calls it
    // once a step after combat, so no state is left between steps.
    void takeFire();
    // Counter for tests: raiders that turned to fight when cornered or caught.
    uint64_t corneredCount() const { return cornered_; }

    // RimWorld's storyteller wealth (wiki "Raid points"): items on the map and carried by the
    // player's pawns, and the player's own pawns (colonists, tame animals), at their market value,
    // plus buildings at half theirs. Defs without a marketValue count 0.
    float colonyWealth() const { return colonyWealth(rules_.buildingWealthFactor); }
    // The same with buildings at the given share of their value: 1 is RimWorld's map wealth, which sets the colonists'
    // expectations (docs/design/mood.md).
    float colonyWealth(float buildingFactor) const;
    // The adaptation factor now (1 with the impact at 0), and what the difficulty says about it
    // (its adaptationGrowth and adaptationImpact; the narrator sets them with the difficulty).
    float adaptationFactor() const;
    void setAdaptation(float growth, float impact);
    // How hard the next event or quest is and why (docs/design/difficulty.md). Every number that goes into it.
    struct Threat {
        int level = 1;            // the main character's
        float wealth = 0.0f;      // colonyWealth
        float fighters = 0.0f;    // colonists, plus the colony's mechs by their combat power
        float gearEach = 0.0f;    // market value a colonist wears and carries, on average
        float base = 0.0f;        // counts in full
        float levelPart = 0.0f;   // what the levels add, after its share
        float colonyPart = 0.0f;  // what people and wealth add, after its share
        float dayFactor = 1.0f;
        float relief = 1.0f;      // under 1 for a while after losses (events only)
        float difficulty = 0.0f;  // (base + levelPart + colonyPart) x dayFactor x relief; `base` of it is one enemy
        float enemyCost = 0.0f;   // raid points of one enemy as well equipped as the colony's people
        float points = 0.0f;      // before the limits
    };
    Threat threat(bool quest) const;
    // The raid points an event that comes by itself gets now, between minPoints and maxPoints.
    float threatPoints() const { return threatPoints(1.0f); }
    // The same with another factor before the limits: the narrator's difficulty and points factor (T1).
    float threatPoints(float scale) const;
    // The raid points a quest of ordinary effort gets now: led by the main character's level more than by wealth, and
    // times the game difficulty's threat scale.
    float questPoints() const;
    void setQuestScale(float scale) { questScale_ = scale; }
    // What things without a market value of their own are worth: their recipe and materials (most guns and armour).
    void setValues(const RoomStats* values);
    // The main character's level, and the player's changes to the rules above (key, usual value).
    void setLevel(std::function<int()> level) { level_ = std::move(level); }
    void setThreatTuning(std::function<float(const char*, float)> tuning) { threatTuning_ = std::move(tuning); }
    // The player's living colonists on the map.
    int colonistCount() const;

    // Commands. False, with a reason in plain words, when they can't be done.
    // A raid of `faction` (a Factions defName) with `points` (0: threatPoints()) walks in at `edge`
    // (0 north, 1 east, 2 south, 3 west, -1 any, kRaidByLander by its landers). With -1 an assault of a faction that has
    // landers comes down in them at its chance: the squad exists at once, its people step out when they touch down.
    bool startRaid(const std::string& faction, float points, int edge, std::string& error);
    // Exactly `count` of a faction's cheapest raiders, coming straight in from any side: a quest's pursuers.
    bool startParty(const std::string& faction, int count, std::string& error);
    // F12: the same with a strategy. `hour` 0 to 23.99 waits for that hour of the day (a raid at night; the
    // next one, today or tomorrow), -1 comes now. Fails when the strategy has nothing to work with (thieves
    // with no loose items, kidnappers with no colonist, sappers with no wall in the way are fine).
    bool startRaid(const std::string& faction, float points, int edge, RaidStrategy strategy, float hour, std::string& error);
    // One fighter of a skirmish squad: the weapon in its hands (empty: none) and what it wears (each thing with its stuff,
    // empty for a thing made of none). Nothing to wear is a naked fighter.
    struct SkirmishWear {
        std::string thing;
        std::string stuff;
    };
    struct SkirmishFighter {
        std::string weapon;
        std::vector<SkirmishWear> apparel;
        std::string lineage;  // Lineages defName; empty: its faction's own people
    };
    // A squad of `faction` set down one pawn to each of `cells`, armed and dressed as `fighters` says (one to each cell, in
    // order), every pawn a whole person made as a raider is (traits, looks), fighting as an Assault raid that goes for
    // `target` (the Debug battle, docs/design/battlefield.md). Every faction is the enemy of every other, so two squads of
    // different factions fight each other. Returns the new squad's id, or 0 with `error` in plain words.
    uint32_t startSkirmish(const std::string& faction, const std::vector<SkirmishFighter>& fighters, const std::vector<CellPos>& cells,
                           CellPos target, std::string& error);
    // One person of `faction` who belongs to no squad and only stands there, dressed and armed as `look` says: a target to shoot
    // at (DevStill, docs/design/dev-events.md).
    Entity makeTarget(const std::string& faction, const SkirmishFighter& look, CellPos cell);
    // The strategy a raid of these points would pick now, by the rules' weights: sappers favoured when no edge
    // reaches the colony, drop pods only from dropPodsMinPoints, thieves only when loose items exist, kidnappers
    // only when colonists do, sieges only from siegeMinPoints and for a faction that can build (not a neolithic one;
    // an empty `faction` is any). Draws from the sim's Rng, so call it from the sim.
    RaidStrategy pickStrategy(float points, const std::string& faction = std::string());
    // The raid of a faction that thinks ahead (Factions `tactics` 2) may send scouts first: true when they are on their way and
    // the raid waits for them (`squad` is theirs). Draws from the sim's Rng.
    bool scoutFirst(const std::string& faction, float points, uint32_t& squad);
    // A whole sentence or two for the player's letter: who has come and what for.
    std::string describe(const Squad& squad) const;
    // Who to use as an enemy where `faction` is asked for: itself once it has shown itself, else who stands in for it
    // (Factions `emerges`, `beforeThen`).
    std::string foeNow(const std::string& faction) const;
    // Nobody knows of it yet (Abductors, Scouts): the narrator says nothing.
    bool unseen(uint32_t squad) const;
    // Where outsiders walk in: `target` is the player's colonist nearest the middle (else the middle) and `entry` a cell
    // near a map edge (`edge` 0 to 3, or -1 for any) that can reach it. False, with a reason, if there is no way in.
    bool findEntry(int edge, CellPos& target, CellPos& entry, std::string& error);
    bool soundAlarm(bool on, std::string& error);
    bool setRole(Entity pawn, DefenseRole role, bool hasSpot, CellPos spot, std::string& error);
    // The room at `cell` is where Shelter colonists go; `clear` takes the mark off.
    bool markShelter(CellPos cell, bool clear, std::string& error);

    // Squads think, routed raiders leave at the edge, the alarm looks for enemies and calls the
    // colonists up or sends them back. Runs after the job system, before the fighters.
    void step();

    // A pawn walks off the map for good (its gear goes with it): a PawnLeftMap event, then it is destroyed.
    void leaveMap(Entity pawn);
    // Takes a pawn off the map with all it has, without a word.
    // Call before a thing is destroyed: it leaves its squad.
    void forget(Entity thing);
    // A Faction id for a Factions def: the same def always gets the same id.
    FactionId factionId(const std::string& faction);
    DefenseRole roleOf(Entity pawn) const;
    // The same checks as setRole and markShelter, changing nothing: what the defence window shows.
    bool checkRole(Entity pawn, DefenseRole role, bool hasSpot, CellPos spot, std::string& error) const;
    bool checkShelter(CellPos cell, std::string& error) const;
    // Too hungry or tired to answer the alarm (`RaidRules::alarmEatBelow`, `alarmSleepBelow`): it is let off to eat or sleep, unless an enemy that can see it is
    // within `keepWorkingRadius`.
    bool excusedToEat(Entity pawn) const;

    const RaidState& state() const { return state_; }
    // After loading a save. False if it doesn't fit the defs.
    bool restore(RaidState state, std::string& error);
    void hashState(StateHasher& h) const;
    void hashThing(Entity e, StateHasher& h) const;

    // Landers: who they land with, and the people of one that touched down or was lost on the way.
    void setLanding(LandingSystem* landing) { landing_ = landing; }
    void setAirdrop(AirdropSystem* airdrop) { airdrop_ = airdrop; }
    // One of a squad's people out of a craft overhead, enlisted and armed; kNoEntity when it is all over and it stays in its seat.
    bool dropping(uint32_t squad) const;  // its craft are on their way over
    Entity paratrooper(uint32_t squad, const std::string& kind, CellPos cell);
    // One more of the squad where it came in, over and above what its points paid for (a chief who leads it).
    Entity joinSquad(uint32_t squad, const std::string& kind);
    void disembark(const Shuttle& lander);
    void landerLost(const Shuttle& lander);

private:
    LandingSystem* landing_ = nullptr;
    AirdropSystem* airdrop_ = nullptr;

    struct PawnKind {
        std::string defName;
        std::string race;
        float combatPower = 0.0f;
        std::vector<std::string> weapons;
        struct Wear {
            std::string thing;
            float chance = 1.0f;
            std::string stuff;  // what it is made of, for things made of a stuff (a clan warrior's wooden shield)
        };
        std::vector<Wear> apparel;
        TroopSpec troops;  // its faction's, with its own on top; combatPower has its cost in
    };

    // Reads a PawnKinds def; false with `error` when a raider can't be made of it.
    bool readPawnKind(const std::string& name, const Def* faction, PawnKind& out, std::string& error) const;
    // Sends as many of `kinds` as fit down in landers and takes them off the list; returns how many are on their way.
    int sendDrop(const Squad& squad, std::vector<std::string>& kinds, CellPos& entry);
    int sendLanders(const Squad& squad, std::vector<std::string>& kinds, CellPos& entry);
    // Every other free cell round `from`, nearest first.
    std::vector<CellPos> cellsFrom(CellPos from, size_t count) const;
    int party_ = 0;  // while startParty runs: how many come, whatever the points
    void enlistRaider(Squad& squad, const PawnKind& kind, CellPos cell);
    void thinkSquad(Squad& squad);
    // A raider of `race` at `cell` for `squad`: a whole person made like a colonist (made again if it won't fight), with
    // looks, faction and Raider; kNoEntity if it can't stand there.
    Entity makeRaider(const std::string& race, CellPos cell, const Squad& squad, const std::string& kind, bool kidnapper, const TroopSpec* troops = nullptr,
                      uint64_t* seed = nullptr, const std::string& people = std::string());
    // Puts a thing (a weapon or apparel; `stuff` empty: made of none) on `pawn`, or destroys it if it can't be equipped.
    bool atHome(const Squad& squad, Entity pawn) const;
    void giveGear(Entity pawn, CellPos cell, const std::string& thing, const std::string& stuff);
    // A fighter holding a one-handed melee weapon with no shield gets a medium shield on its arm (sneed 2026-12-10: "the
    // default will be for pawns to wield a shield with 1 hand melee weapon"): wood for a neolithic faction, steel otherwise.
    void giveDefaultShield(Entity pawn, CellPos cell, const std::string& faction);
    // A shield belt for some who come with a melee weapon (RaidRules `belts`, docs/design/shield-belts.md): `power` its
    // kind's combat power, `seed` its own, so that nothing else about the raid changes.
    void giveShieldBelt(Entity pawn, CellPos cell, const std::string& faction, float power, uint64_t seed);
    // F12.
    bool pickWayIn(const std::string& faction, int edge, CellPos target, CellPos& entry);
    bool pickEntry(int edge, CellPos target, bool needReach, CellPos& entry);
    void stepStrategies();
    // Whether a people carries this one off (Factions `takes`), and never the protagonist or somebody already taken.
    bool mayTake(const std::string& takes, Entity pawn) const;
    void abduct(Entity pawn, Entity captive, Squad& squad);
    // Everybody near who answers an attack goes after whoever carries `captive` off.
    void callRescue(Entity captor, Entity captive);
    void thinkBreach(Squad& squad);
    void thinkLoot(Squad& squad);
    void thinkKidnap(Squad& squad);
    // What the factions come for (RaidGoals.cpp, docs/design/factions.md).
    bool pickSabotage(CellPos from, Entity& building, CellPos& beside);
    void setMission(Squad& squad);
    void thinkMission(Squad& squad);
    void thinkSabotage(Squad& squad);
    void thinkCreep(Squad& squad);
    void thinkFrenzy(Squad& squad);
    void thinkScouts(Squad& squad);
    void stepMission(Squad& squad);
    void missionDone(Squad& squad, const char* words);
    void reveal(Squad& squad);
    CellPos preyOf(const Squad& squad, float x, float y, bool& found) const;
    bool lookout(const Squad& squad, int stop, CellPos& out);
    void letter(int kind, const std::string& text, CellPos cell, uint32_t squad);
    void deed(const Squad& squad, Entity thing, Entity target, const std::string& what);
    bool night() const;
    // Sieges (docs/design/sieges.md).
    bool planSiege(Siege& siege, float points, CellPos entry, CellPos target, std::string& error);
    void thinkSiege(Squad& squad, float lost);
    void siegeOrders(Squad& squad);
    void stepSiege(Squad& squad);
    void finishBuild(Squad& squad, SiegeBuild& build);
    void dropShells(Squad& squad, int count);
    int siegeShells(const Squad& squad, std::vector<Entity>* stacks) const;
    void siegeAim(const Squad& squad, Entity mortar);
    void startAssault(Squad& squad, const char* why);
    void siegeEvent(const Squad& squad, std::string message);
    CellRect buildRect(const SiegeBuild& build) const;
    void flee(Entity pawn, Squad& squad);
    bool findBreach(const Squad& squad, CellPos from, CellPos& wall, CellPos& approach) const;
    bool blockedFromColony(CellPos from, CellPos target) const;
    bool colonyWalledOff();
    void leaveAtEdge(Squad& squad);
    void thinkAlarm();
    void thinkAdaptation();
    void setAlarm(bool on, const char* why);
    DefenseRole alarmRole(Entity pawn) const;
    void callUp(Entity pawn, const std::vector<Entity>& spotted);
    CellPos defensePoint(Entity pawn, const DefensePlan* plan);
    CellPos shelterCell(Entity pawn);
    // Where the shelter rules see danger: able enemies (not calm animals, prisoners, visitors or the downed) and brood mounds.
    std::vector<Position> shelterDangers() const;
    CellPos exitCell(Entity pawn, const Squad& squad, bool* reachable = nullptr);
    void corner(Entity pawn, const char* why);
    bool nearestFree(float x, float y, int level, CellPos from, int radius, CellPos& out);
    float strength(Entity pawn) const;
    bool canSee(Entity watcher, Entity pawn) const;
    void squadEvent(const Squad& squad, EventType type, std::string message);
    int64_t now() const;

    Things& things_;
    Map& map_;
    Rooms& rooms_;
    CombatSystem& combat_;
    HealthSystem& health_;
    JobSystem& jobs_;
    FighterSystem& fighters_;
    const DefDatabase& defs_;
    const GameTime& time_;
    Rng& rng_;
    RaidRules rules_;
    RaidState state_;
    float adaptGrowthRate_ = 1.0f;  // the difficulty's, not saved
    float adaptImpact_ = 1.0f;
    std::vector<float> marketValue_;  // per def id, without the stuff it is made of
    const RoomStats* values_ = nullptr;
    float valueOf(Entity thing, DefId def) const;
    std::vector<float> armor_;        // per def id: gear.mitigation.sharp / 50 of armour
    std::vector<float> fighterPower_;  // per def id: race.combatPower of mechs
    float questScale_ = 1.0f;          // the difficulty's threatScale; the narrator sets it, not saved
    std::function<int()> level_;
    std::function<float(const char*, float)> threatTuning_;
    std::vector<Event>* events_ = nullptr;
    bool peace_ = false;
    const SpawnWish* wish_ = nullptr;  // only while a developer event is being made
    std::function<void(Entity, uint64_t, bool, const std::string&)> looks_;
    std::function<void(Entity)> coldDresser_;
    std::function<bool(CellPos)> unsafe_;
    std::vector<Position> dangers_;  // cache: shelterDangers this step
    bool dangersKnown_ = false;
    std::function<bool()> busy_;
    std::function<void(const std::vector<Entity>&, const std::string&, float, uint32_t)> mounts_;
    std::function<void(Entity)> leaves_;
    std::function<void(Entity, Entity)> lifter_;
    std::function<Entity(Entity)> snatched_;
    std::function<bool(Entity)> wings_;
    std::function<bool(const std::string&, CellPos, CellPos&)> homes_;
    std::function<bool(const std::string&, CellPos, Entity)> keeper_;
    std::function<bool(const std::string&, Entity)> taker_;
    ThrowSystem* thrown_ = nullptr;
    std::function<bool(Entity, CellPos)> tooHot_;
    int traitPoints_ = -1;
    uint64_t cornered_ = 0;
    std::vector<uint32_t> exposed_;  // hidden squads hit since the last step; emptied by stepStrategies in the same step's turn
    std::vector<std::pair<Entity, Entity>> underFire_;  // (colonist, attacker) hurt this step; emptied by takeFire
    CommanderSystem* commander_ = nullptr;
    Construction* construction_ = nullptr;
    ArtillerySystem* artillery_ = nullptr;
    FuelSystem* fuel_ = nullptr;
};

COLONY_API const char* defenseRoleName(DefenseRole role);
COLONY_API const char* squadStateName(SquadState state);
COLONY_API const char* raidStrategyName(RaidStrategy strategy);
COLONY_API const char* siegeStageName(SiegeStage stage);
// The strategy with this name ("Assault", "Sappers", ...); false if there is none.
COLONY_API bool raidStrategyFromName(const std::string& name, RaidStrategy& out);

}  // namespace colony
