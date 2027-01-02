#pragma once

#include "ColonySim/SpawnWish.h"
#include "ColonySim/AnimalLook.h"
#include "ColonySim/Api.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Random.h"
#include "ColonySim/ThreatMap.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace colony {

struct AnimalCare;
class CombatSystem;
class Farming;
class WildlifeSystem;
struct FireCell;
class Fire;
class FighterSystem;
class ThrowSystem;
class HealthSystem;
class Husbandry;
class Map;
class MeleeSystem;
class Pathfinder;
class Plants;
class StateHasher;
class Things;

// Animals on the map (task N1, docs/design/animal-life.md): wild herds placed by biome when the map
// is made, walking about in herds, grazing on the plant layer, sleeping, coming in and going out at
// the map edges to keep the wild population at the biome's density, and corpses that clear away.
//
// An animal is a pawn whose def says `race.intelligence: "Animal"`. It has a body and health like
// any pawn (health.md) and no Worker, so the job system leaves it alone; `Things::make` gives it the
// `Animal` component below. Hunting, taming, breeding and fighting come with N2 to N5.
//
// Unreal does not include this header: it reads `food`, `asleep` and the life stage from the snapshot.

// The side of every wild animal (and of every animal until N3 lets the player tame one). Fighters
// never take an animal for an enemy on their own (docs/design/animal-life.md).
inline constexpr FactionId kWildFaction = 100;

// Whether an animal's straight walk from (x0, y0) to (x1, y1) crosses a door or a fence, which animals can't pass
// (the cell it starts in doesn't count, so one standing in a gate can step out).
bool animalLineCrossesDoor(const Map& map, float x0, float y0, float x1, float y1, int level);

enum class AnimalMode : uint8_t {
    Idle,      // standing about until `until`
    Wander,    // walking to `goal` (a wander spot, or the leader's side)
    GoToFood,  // walking to the plant in `goal`
    Eat,       // eating the plant in `goal` until `until`
    Sleep,     // lying down until `until`
    Leave,     // walking to the map edge at `goal`, to go
    // Tame animals (task N3, docs/design/husbandry.md):
    WaitPath,  // waiting for the path to its zone or its food that AnimalCare::path asked for
    GoToItem,  // walking to the food item (hay, kibble, meat) lying in `goal`
    EatItem,   // eating the item in `goal` until `until`
    // Fights (task N5, docs/design/animal-fights.md):
    Flee,      // running from a fight, a shot or a predator to `goal` until `until`
    Chase,     // running at `enemy`
    Fight,     // in reach of `enemy`, swinging (stands still)
    Feast,     // a predator walking to the corpse of its kill
    Gorge,     // a predator eating the corpse of `enemy` until `until`
    Seized,    // prey caught by a predator: frozen with fear until `until` (the predator renews it while it fights)
    // Animal ways (docs/design/animal-ways.md). Saved as numbers: add at the end only.
    GoToWater, // walking to the bank cell in `goal`
    Drink,     // drinking there until `until`
    Rest,      // fed and at ease, standing or lying about until `until`
    Alert,     // head up, facing what it heard or saw, until `until`
    Stalk,     // a predator creeping up on `enemy`, before the chase
    Roar = 20, // standing and roaring at `enemy` (`race.roarSteps`) until `nextThink`, then the chase (`until` is the chase's end)
    Nuzzle = 21, // a tame animal on its way to a person it likes (`enemy`, no enemy at all) to be petted
    Petted = 22, // beside that person, being petted, until `until`
    Trek = 23    // on the way to `Animal::trekTo`, a leg at a time (docs/design/wildlife.md)
};

// Why a wild animal is on a long walk (docs/design/wildlife.md). Saved as a number: add at the end only.
enum class TrekWhy : uint8_t {
    None,
    Leave,   // off the map, over the edge at `trekTo`
    Roam,    // to other ground: newcomers from the edge, and herds that people have made uneasy
    Pasture, // to better grazing
    Water,
    Crops,   // to a field of the colony's
    Prey     // a hungry predator on the trail of an animal
};

// A burrowing creature's way through the ground (the tunnel wyrm, docs/design/monsters.md "Burrowers"). Saved as a
// number: don't reorder.
enum class BurrowPhase : uint8_t {
    None,    // above ground, as any animal
    Dive,    // digging in where it stands (still on the map, its Burrow clip playing) for `burrowSteps`
    Under,   // off the map, tunnelling at (`burrowX`, `burrowY`) towards its enemy for at most `burrowSteps`
    Emerge   // burst up out of the ground (back on the map, its Emerge clip playing) for `burrowSteps`
};

// What an animal has against the colony. Anything but Calm is an enemy to the fighter AI.
enum class AnimalTemper : uint8_t {
    Calm,
    Hunting,    // a predator after a pawn
    Revenge,    // fighting back at whoever hurt it, for a short time
    Manhunter   // after every colonist it can see, for hours
};

// On every animal. Every field is saved and hashed.
struct Animal {
    bool started = false;      // set up by the system on its first look (food, side, sleep hours)
    bool wild = true;          // wild animals come, go and keep to their herd; N3 makes tame ones
    bool feeding = false;      // hungry, and eating until it is full
    uint8_t sleepShift = 0;    // hours its sleep is later than the rules' hours (0 to 2)
    uint32_t herd = 0;         // 0: alone; else the herd's id, and the lowest id of the living members leads it
    int64_t bornAt = 0;        // game second; below 0 for an animal older than the game
    int64_t diedAt = -1;       // game second the system saw it dead, or -1
    float food = 0.0f;         // nutrition, up to its body size (as RimWorld's food need)
    int64_t foodAt = 0;        // game second `food` was worked out for
    AnimalMode mode = AnimalMode::Idle;
    int64_t until = 0;         // game second the mode ends (Idle, Eat, Sleep)
    int64_t nextThink = 0;     // game second of its next decision
    int64_t staysUntil = 0;    // a newcomer from the edge won't leave again before this game second
    CellPos goal;              // Wander, GoToFood, Eat, Leave, Flee, Feast
    // N5 (docs/design/animal-fights.md).
    AnimalTemper temper = AnimalTemper::Calm;
    Entity enemy = kNoEntity;  // whom it chases, fights or has killed and eats (Chase, Fight, Feast, Gorge)
    int64_t temperUntil = 0;   // game second a Revenge or Manhunter temper ends
    int64_t huntAfter = 0;     // a predator looks for prey again from this game second
    // Burrowers (a def with a `burrow` block): where it is in a dive, a tunnel or an emergence.
    BurrowPhase burrow = BurrowPhase::None;
    int burrowSteps = 0;       // steps left of the phase
    float burrowX = 0.0f;      // metres: where it is under the ground (Under), level 0
    float burrowY = 0.0f;
    int64_t burrowAfter = 0;   // it may dig in again from this game second
    // Animal ways (docs/design/animal-ways.md).
    int64_t drinkAt = 0;       // game second it gets thirsty
    int64_t alertAfter = 0;    // it doesn't look up at the same kind of thing again before this
    float fleeX = 0.0f;        // what it runs from (metres), for the next leg of a long flight
    float fleeY = 0.0f;
    uint8_t fleeLegs = 0;      // legs left to run after this one
    // Wildlife (docs/design/wildlife.md).
    TrekWhy trek = TrekWhy::None;
    CellPos trekTo;
    int64_t trekUntil = 0;     // it gives the walk up at this game second; without one, it starts no other before it
    bool raider = false;       // in a field: it eats crops too
    float eaten = 0.0f;        // on a dead animal: the share of its meat that is gone
    float bodyShare = 1.0f;    // the share of its adult hit points last given to its Health (`stageHp`), for the save
};

// When an animal is up and about.
enum class AnimalHours : uint8_t { Day, Night, Dusk };

struct BurrowView;  // Snapshot.h

// How a hive insect finds its way (`race.tracker`, AnimalTrack.cpp, docs/design/monsters.md "Insects think"): a path round
// walls and through caves to whoever it is after, or to a noise it goes to look at, and the door or wall it breaks on the
// way. Only on an animal that has needed one.
enum class TrackPhase : uint8_t { None, Wait, Follow, Break };
enum class TrackTask : uint8_t { Chase, Search, Home };  // after its enemy; calm, on its way to a noise; calm, back to its mound
struct InsectTrack {
    TrackTask task = TrackTask::Chase;
    TrackPhase phase = TrackPhase::None;
    PathTicket path;           // Wait: the path it asked for
    CellPos goal;              // where the path goes (the enemy's cell when it was asked for, or the noise)
    Entity blocker = kNoEntity;  // the building at the end of the path that it has to break
    int64_t again = 0;         // it asks for no other path before this step
};

// How a kind keeps together (`race.flock`; docs/design/big-animals.md): spread out grazing, a family round its young, a flock
// flank to flank, or hunters well apart.
enum class AnimalFlock : uint8_t { Loose, Family, Tight, Pack };

// How much room an animal's body takes and how it moves it, at the size it is drawn.
struct AnimalBody {
    float ahead = 0.0f;        // metres from its middle to its nose and tail; 0 for one of a person's size or less
    float side = 0.0f;         // and to its flanks
    float massKg = 0.0f;
    float turnPerStep = 0.0f;  // radians a step it turns at the most; 0: at once
    float gather = 0.0f;       // share of its pace it gathers or loses each step; 0: as people do
    bool calm = true;
};

// The numbers (AnimalRules in data/defs/Rules/AnimalRules.json, all ours: RimWorld's animals have
// no herd walking to copy).
struct AnimalRules {
    int idleMin = 8;               // seconds an animal stands before its next walk
    int idleMax = 45;
    float wanderChance = 0.6f;     // of leaving the standing spot at each decision
    float wanderMin = 4.0f;        // metres of a wander walk
    float wanderMax = 14.0f;
    float wanderSpeed = 0.6f;      // share of its top speed it walks at
    float herdRadius = 4.5f;       // a follower stands within this of its leader
    float herdPull = 9.0f;         // and walks back at once when further than this
    float grazeRadius = 10.0f;     // metres it looks for a plant to eat
    float hungryBelow = 0.5f;      // share of its food capacity under which it eats
    float fullAt = 0.9f;           // and eats on until it is this full
    float minPlantGrowth = 0.1f;   // it won't eat a sprout
    int eatSeconds = 8;
    int sleepStartHour = 21;       // diurnal animals sleep from here ...
    int sleepEndHour = 5;          // ... to here
    int nocturnalStartHour = 7;
    int nocturnalEndHour = 17;
    std::vector<std::string> nocturnal;  // def names that sleep by day
    float edgeReach = 8.0f;        // metres from the map edge within which an animal may leave
    float leaveChance = 0.001f;     // per decision there; four times that while the wild herd is over its density
    float entryChance = 0.35f;     // per game hour that a group walks in, while the wild herd is under its density
    float underTarget = 0.9f;      // share of the biome's density under which animals come in
    float overTarget = 1.15f;      // and over which they leave faster
    float areaPerDensity = 10000;  // square metres one unit of the biome's animalDensity covers
    float groupSpread = 3.5f;      // metres round its spot a new group is placed
    float startClearRadius = 25;   // no animal is placed this close to a colonist when the map is made
    int corpseDays = 15;           // game days a corpse lies there
    float startAgeMax = 0.5f;      // placed animals are as old as this share of their life expectancy at most
    // N5 (animal-fights.md, all ours except meatNutrition).
    float scareRadius = 22.0f;     // calm animals this close to a shot or a blow in a fight run from it
    float fleeDistance = 20.0f;    // how far they run
    int fleeSteps = 240;           // and for how long, at most
    float herdAlert = 20.0f;       // herd mates this close to a hurt animal run too
    float manhunterChanceFlagged = 0.5f;   // chance a hurt animal that `race.manhunterOnDamage` turns manhunter
    float manhunterChancePredator = 0.2f;  // a hurt predator
    float manhunterChanceOther = 0.02f;    // any other
    int manhunterSteps = 7200;     // a manhunter stays one for this long (two game hours)
    int revengeSteps = 300;        // a hurt predator or tusker that fights back stays at it this long
    float manhunterSight = 45.0f;  // metres a manhunter spots a colonist at
    float chaseGiveUp = 60.0f;     // a chase is dropped when the enemy gets this far away
    float revengeGiveUp = 100.0f;  // ... and one fighting back (Revenge) this far (sneed 2026-12-15)
    int huntChaseSteps = 1200;     // a hunt that has not caught its prey by then is given up
    float preyFleeSpeed = 0.8f;    // share of its top speed prey runs at from a predator (the predator runs flat out)
    int huntCooldown = 900;        // and the predator does not look for prey again for this long
    int huntLook = 300;            // nor when it found none
    float predatorHungryBelow = 0.4f;  // share of its food capacity under which a predator hunts
    float huntRadius = 35.0f;      // metres a predator looks for prey
    float preyMaxRatio = 1.5f;     // prey up to this times the predator's body size
    float loneRadius = 10.0f;      // a pawn with no other colonist this close is alone
    int gorgeSteps = 240;          // eating a kill
    int seizedSteps = 90;          // prey in a predator's jaws stands frozen this long, renewed while the predator keeps at it
    float meatNutrition = 0.05f;   // nutrition per unit of meat (RimWorld's raw meat)
    // Animal ways (docs/design/animal-ways.md, all ours; RimWorld's animals don't drink, look up or creep).
    float strollPace = 0.04f;      // metres a step an animal of a person's size walks at when nothing hurries it (1.2 m/s)
    float trotBeyond = 20.0f;      // metres: a longer way than this is trotted (wanderSpeed)
    float starvingBelow = 0.2f;    // share of its food capacity under which it trots to its food
    float youngShare = 0.25f;      // of a herd's members after the second, the share that are young
    int nuzzleRange = 40;          // metres a tame animal goes to a person to be petted
    int nuzzleWalkSeconds = 900;   // it gives up when it has not caught up with them by then
    int pettedSeconds = 300;       // how long it is petted
    int drinkEvery = 36000;        // game seconds between drinks, about
    int drinkSeconds = 240;
    int drinkRadius = 45;          // cells it looks for water within
    int drinkRetry = 10800;        // and how long until it looks again when there is none
    float restChance = 0.7f;       // of lying about instead of standing, at midday or for a fed predator
    int restMin = 600;
    int restMax = 2400;
    int restStartHour = 11;        // midday, for those that are about by day
    int restEndHour = 14;
    int duskNightStart = 23;       // animals of dusk and dawn sleep in the dead of night ...
    int duskNightEnd = 3;
    int duskDayStart = 10;         // ... and through the heat of the day
    int duskDayEnd = 16;
    float noticePredator = 12.0f;  // metres prey sees a predator that is about at
    float noticeStalker = 7.0f;    // and one that is creeping up
    float noticeChase = 24.0f;     // and one that is running something down
    float noticePerson = 9.0f;     // and a person on foot, for an animal of wildness 0.7
    float noticeAsleep = 0.4f;     // share of those for a sleeping animal
    float bolderAt = 2.0f;         // body size from which it stands its ground against a person
    float shyDistance = 12.0f;     // metres it goes when a person comes too near
    float shySpeed = 0.5f;         // share of its top speed
    int alertSeconds = 120;        // how long it keeps its head up
    int alertCooldown = 600;
    float hearShot = 60.0f;        // metres at which a shot (or a blast, x2) makes it look up
    float blastScare = 45.0f;      // metres it runs from a blast at
    float quietScare = 0.6f;       // a weapon with its own noiseRadius scares within this share of it
    float fireRadius = 12.0f;      // metres it runs from flames at
    float pounceRange = 10.0f;     // a creeping predator breaks into its run this close
    float roarBeyond = 7.0f;       // metres: one that roars (`race.roarSteps`) does so at a person further off than this
    float stalkSpeed = 0.28f;      // share of its top speed it creeps at
    int stalkSteps = 1800;         // the longest creep
    int sprintSteps = 450;         // a predator that hunts alone gives up its run after this long
    float packRange = 30.0f;       // pack mates this close join the hunt, and share the kill
    // Size and movement (docs/design/big-animals.md).
    float bodyLength = 0.35f;      // metres of length per cube root of kg: a horse 2.7, an elephant 6
    float bodySide = 0.058f;       // metres from middle to flank per cube root of kg: a horse 0.45, an elephant 1.0
    float bodyLeast = 0.5f;        // metres: a body reaching less far than this from its middle keeps a person's room
    float turnSlowKg = 100.0f;     // from this weight a body turns slowly and gathers speed slowly
    float turnDegrees = 45.0f;     // a second, an animal of five tonnes; lighter ones by the root of their weight
    float turnHurried = 2.0f;      // times that in a fight or running for its life
    float gatherSeconds = 1.5f;    // until an animal of five tonnes is at its pace; by the cube root of the weight
    float neverTrotKg = 1500.0f;   // from this weight it walks however far it goes
    float calmFroude = 0.09f;      // speed squared over gravity times leg length: grazing about
    float tripFroude = 0.25f;      // and a long way, for one that never trots
    float packPrey = 0.25f;        // and each lets them take prey this much bigger
    // Wildlife (docs/design/wildlife.md, all ours).
    float trekPace = 1.3f;         // a herd on a long walk, against its stroll
    float trekLeg = 26.0f;         // metres of one leg
    int trekSteps = 129600;        // it gives up a long walk after this long (a day and a half)
    float bornOnMap = 0.4f;        // share of the young that are born in sight, of those due on the map
    float unrestShy = 250.0f;      // unrest (0 to 1000) from which the wildest kinds keep away from a place ...
    float unrestTame = 750.0f;     // ... and the least wild
    float pastureRadius = 120.0f;  // metres a hungry herd goes for better grazing
    float waterRadius = 220.0f;    // and for water
    float cropRadius = 90.0f;      // metres plant-eaters smell a ripening field at
    float cropChance = 0.12f;      // of going for it, at each look round while hungry
    int cropGraceDays = 6;         // not in the first days
    int cropsPerDay = 14;          // plants the wild animals take from the colony's fields in a day, at most
    float carrionRadius = 60.0f;   // metres predators smell a dead animal at
    float carrionBelow = 0.7f;     // share of its food capacity under which one goes to eat there
    int carrionDays = 3;           // days it is worth eating; one mostly eaten is gone after that
    float trailRadius = 140.0f;    // metres a hungry predator follows the trail of prey for
};

struct AnimalStats {
    uint64_t arrived = 0;   // animals that walked in from the edge
    uint64_t left = 0;      // animals that walked off the edge
    uint64_t grazed = 0;    // plants eaten
    uint64_t cleared = 0;   // corpses that rotted away
    uint64_t manhunters = 0;  // animals that turned manhunter
    uint64_t revenges = 0;    // animals that fought back at whoever hurt them
    uint64_t hunts = 0;       // hunts begun
    uint64_t kills = 0;       // hunted prey that died
    uint64_t meals = 0;       // kills eaten
    uint64_t scares = 0;      // animals that ran from a fight
    uint64_t drinks = 0;      // drinks taken
    uint64_t alerts = 0;      // times one looked up
    uint64_t shied = 0;       // times one moved off from a person
    uint64_t stalks = 0;      // hunts begun by creeping up
    uint64_t packHunts = 0;   // pack mates that joined one
    uint64_t fireFlights = 0; // flights from flames
    uint64_t born = 0;        // young born to wild animals on the map
    uint64_t treks = 0;       // long walks begun, by herds and loners
    uint64_t scavenged = 0;   // times one went to eat from an animal that was dead already
    uint64_t crops = 0;       // plants eaten in the colony's fields
};

// What the save keeps of the system itself; the animals are components.
struct AnimalSaved {
    bool populated = false;
    int percent = 0;
    uint64_t rngState = 0;
    uint64_t rngIncrement = 0;
    uint32_t nextHerd = 1;
    bool over = false;     // the wild herd was over its density at the last hourly count
    AnimalStats stats;
    // How uneasy animals are about each 16 m square of the map, 0 to 1000, by y then x; empty: all quiet.
    std::vector<uint16_t> unrest;
    int64_t cropDay = -1;  // the day `cropsEaten` is of
    int cropsEaten = 0;
};

// The component a freshly made animal gets: an adult, full of the defaults. Used by Things::make.
COLONY_API Animal makeAnimalFor(const Def& def);

class COLONY_API AnimalSystem {
public:
    // `biome` names the Biomes def that says which animals live here and how many.
    AnimalSystem(Things& things, Map& map, Plants& plants, HealthSystem& health, const DefDatabase& defs,
                 const GameTime& time, uint64_t seed, const std::string& biome);
    ~AnimalSystem();
    AnimalSystem(const AnimalSystem&) = delete;
    AnimalSystem& operator=(const AnimalSystem&) = delete;

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Whom to ask where animals come in while a developer event is being made (SpawnWish.h).
    void setWish(const SpawnWish* wish) { wish_ = wish; }
    // A mad or angry animal is itself again. False if it was calm.
    bool calm(Entity animal);
    // Developer option "Nobody turns hostile" (docs/design/dev-travel.md).
    void setPeace(bool on) { peace_ = on; }
    const AnimalRules& rules() const { return rules_; }

    // Fills the map with wild herds up to the biome's animal density times `percent` / 100, away
    // from colonists. Does nothing a second time, or with no biome or no animal for it. After it the
    // system keeps the wild herd at that density: animals come in from the edges when it falls
    // short and go out when it is over (`SimSettings::wildAnimals` calls this when the map is made).
    void populate(int percent);
    // A herd of `count` adults comes in from a map edge and stays `stayHours` before it may leave again (T2's herd
    // migration). `animalDef` names the animal, or is empty for a plant-eater of the biome that doesn't bite. The
    // cell they came in at is `entry`. Empty if no such animal or no free edge.
    std::vector<Entity> arrive(const std::string& animalDef, int count, int stayHours, CellPos& entry);
    bool populated() const { return saved_.populated; }

    // Its body's room and weight now (docs/design/big-animals.md).
    AnimalBody body(Entity animal) const;
    // Whether `who` hunts, fights or works with `body`.
    bool after(Entity who, Entity body) const;
    void setFemale(std::function<bool(Entity)> female) { female_ = std::move(female); }

    // One game second: every animal that is due decides what to do next (about every 5 to 45
    // seconds each); once an hour the wild herd is counted against the biome's density.
    void step();

    // Wakes a sleeping animal (something hurt it, or scared it).
    void wake(Entity animal);
    void setFire(Fire* fire) { fire_ = fire; }  // one that is alight runs about (fire.md "Pawns on fire")
    // Keeps an animal where it is until the game second: a handler is with it (Husbandry::hold).
    void hold(Entity animal, int64_t until);

    // ---- Fights (AnimalFights.cpp, docs/design/animal-fights.md)
    // Melee is how animals bite and claw. Without it they only run.
    void setMelee(MeleeSystem* melee) { melee_ = melee; }
    // The emergence of a burrower knocks down and hurts those over it (docs/design/monsters.md "Burrowers"). Null: it
    // comes up harmlessly.
    void setCombat(CombatSystem* combat) { combat_ = combat; }
    // Carries a raptor's spring (`pounce`). Null: it runs all the way.
    void setFighters(FighterSystem* fighters) { fighters_ = fighters; }
    // Grabs and flings (Thrown.h).
    void setThrown(ThrowSystem* thrown) { thrown_ = thrown; }
    // Burrowers under the ground now (off the map), in id order.
    std::vector<BurrowView> burrows() const;
    // Whether the animal is in a dive, a tunnel or an emergence (its own moves are the burrow's then).
    bool burrowing(Entity animal) const;
    // Counters for tests and simrun.
    uint64_t dives() const { return dives_; }
    uint64_t emergences() const { return emergences_; }
    // ---- Wildlife (AnimalRange.cpp, docs/design/wildlife.md)
    // The animals beyond the map's edge. With it herds come from there and go back, and the young are born; without it the
    // map is topped up from nowhere, as before.
    void setWildlife(WildlifeSystem* wildlife);
    // Whether an animal is a female (Breeding::female). Without it no wild young are born.
    // The colony's fields. Without them no crops are eaten.
    void setFields(const Farming* fields) { fields_ = fields; }
    // Fish-eaters (`race.fisher`) feed from the water at a bank cell: `take` is asked for that much nutrition and says how
    // much there was (the fishing system's stocks). Without it they only drink there.
    void setFishing(std::function<float(CellPos, float)> take) { fish_ = std::move(take); }
    // Another map of a tile with fewer animals than it once had: some of the herds it was made with are not there.
    void thinToWildlife();
    // How uneasy the place makes animals, 0 to 1000: people about, buildings in use, shots.
    int unrestAt(float x, float y) const;
    // Sends the animal's herd (or itself, if alone) on a long walk. False if it is no wild animal that could.
    bool sendHerd(Entity animal, CellPos to, TrekWhy why);
    // The share of a dead animal's meat that is left.
    float meatLeft(Entity corpse) const;
    // Something hurt `victim`: a hurt animal runs, fights back or turns manhunter; its herd runs.
    // Called by the combat code the moment the hit lands.
    void hurt(Entity victim, Entity attacker);
    // The chance a wild animal turns manhunter when hurt (0 for a non-animal); hunters weigh it.
    float manhunterChanceOf(Entity animal) const;
    // Calm animals near the shots and blows among `events[from..]` run from them.
    void scare(const std::vector<Event>& events, size_t from);
    // Sends it running from there whatever its temper (a psychic scream, Dread.h): the metres it runs, 0 when it can't.
    float frighten(Entity animal, float fromX, float fromY, float most, int steps);
    // ---- Animal ways (AnimalWays.cpp, docs/design/animal-ways.md)
    // Animals near flames run from them; `fires` is Fire::all(), keyed by ground cell index.
    void fearFire(const std::map<int, FireCell>& fires);
    // How the animal looks: its own size, build and colours (cosmetic, from the game's seed and its id; AnimalLook.h).
    AnimalLook look(Entity animal, bool female) const;
    uint64_t lookSalt(Entity animal) const;  // what its looks are drawn from
    // Makes the animal an enemy of `target` (and of every colonist if `temper` is Manhunter) at once;
    // the incident tasks use it. False if it is no living animal that could.
    bool enrage(Entity animal, AnimalTemper temper, Entity target);
    // Sends a calm wild animal that is standing about or wandering walking straight back toward `goal` (insects keep to
    // their mounds, Monsters.h; a tracker finds a path if there is no straight way). False if it can't set off now: asleep, eating, fighting or fleeing, or not set up yet.
    bool walkBack(Entity animal, CellPos goal);
    // Whether the fighter AI takes the animal for an enemy.
    bool hostile(Entity animal) const;

    // ---- Incidents (T3, docs/design/disasters.md)
    // The kinds this biome has wild animals of, in def order (a manhunter pack picks among them).
    struct WildKind {
        DefId def;
        float bodySize = 1.0f;
        bool predator = false;
        double commonality = 0.0;
    };
    std::vector<WildKind> wildKinds() const;
    // Brings `count` adults of `def` in at a random map edge, all manhunters for `hours` game hours, the first one's
    // chase set on `target` (a colonist; the rest follow their own sight). Returns how many came, and the first one's
    // cell in `where`.
    int spawnManhunters(DefId def, int count, double hours, Entity target, CellPos& where);
    // Turns one living adult animal, wild or tame, within `range` metres of any of the `anchors` (colonists' cells)
    // manhunter for `hours` game hours, picked by `rng`. Returns it, or kNoEntity if none is near.
    Entity goMad(const std::vector<CellPos>& anchors, float range, double hours, Rng& rng);

    // ---- Tame animals (AnimalCare.cpp, docs/design/husbandry.md)
    // Husbandry says where a tame animal may be and what it eats; the pathfinder lets it walk round walls
    // to its zone and food (without one it only walks straight). Both are set by the sim after construction.
    void setHusbandry(Husbandry* husbandry) { husbandry_ = husbandry; }
    void setPathfinder(Pathfinder* pathfinder) { pathfinder_ = pathfinder; }
    // The food an animal holds now, in nutrition, and the most it can hold; 0 for a thing that is no animal.
    float foodLevel(Entity animal) const;
    float foodCapacity(Entity animal) const;
    // Adds nutrition (up to what it can hold).
    void addFood(Entity animal, float nutrition);
    // Hive insects (AnimalTrack.cpp). Sends a calm tracker to look at a noise at `cell`; it attacks whoever it finds there.
    // False if it can't: not a tracker, busy, or no way to it.
    bool investigate(Entity animal, CellPos cell);
    // Metres within which animals hear a shot of `gun` (its own `noiseRadius`, else AnimalRules.hearShot).
    float hearingOf(DefId gun) const;
    // On its way to a noise or back to its mound.
    bool onErrand(Entity animal) const;
    // Sends a tame animal walking to a cell, round walls if need be (a male setting out for a female, Breeding.h). False if it
    // can't set off now: it is wild, asleep, not set up yet, or waiting for another path.
    bool goTo(Entity animal, CellPos goal);
    // A tame animal that has learned to haul works while it is awake, fed and unhurt (the job system asks).
    bool mayWork(Entity animal) const;

    // ---- Questions
    // Living animals on the map, wild ones, and their weight in body sizes against what the biome wants.
    size_t livingCount() const;
    size_t wildCount() const;
    float wildWeight() const;
    float targetWeight() const;
    // 0 baby, 1 juvenile, 2 adult (the order of the def's `race.lifeStages`); -1 for a thing that is no animal.
    int lifeStage(Entity animal) const;
    // The def's body size times the stage's factor; 0 for a thing that is no animal.
    float bodySize(Entity animal) const;
    // In its last life stage: old enough to mate, to give milk and wool, to work. False for a thing that is no animal.
    bool isAdult(Entity animal) const;
    // Food as a share of the animal's capacity, 0 to 1; -1 for a thing that is no animal.
    float foodShare(Entity animal) const;
    bool asleep(Entity animal) const;
    // The leader of the animal's herd: the living member with the lowest id; the animal itself if alone.
    Entity leaderOf(Entity animal) const;

    const AnimalStats& stats() const { return saved_.stats; }

    // Saving, loading and the state hash (docs/design/saves.md).
    AnimalSaved saved() const;
    // `rngState` and `rngIncrement` are put back too.
    void restore(const AnimalSaved& state);
    // Adds the system's own state to the hash; nothing at all before `populate`, so games without
    // animals hash as they always did.
    void hashState(StateHasher& h) const;
    // Adds one thing's animal component to the hash, if it has one.
    void hashThing(Entity e, StateHasher& h) const;

private:
    struct Stage {
        int64_t minAgeSeconds = 0;
        float bodySizeFactor = 1.0f;
        float healthFactor = 1.0f;  // `healthScaleFactor`: the share of its adult hit points
        float foodFactor = 1.0f;
    };
    struct Kind {
        DefId def;
        float topSpeed = 0.1f;     // metres per step
        float bodySize = 1.0f;
        float massKg = 60.0f;
        float leg = 0.5f;          // metres, ground to hip
        float ahead = 0.0f;        // AnimalBody, grown
        float side = 0.0f;
        AnimalFlock flock = AnimalFlock::Loose;
        float foodPerDay = 1.0f;
        bool grazer = false;       // eats plants: herbivores and omnivores
        AnimalHours hours = AnimalHours::Day;
        float wildness = 0.5f;       // `race.wildness`: how shy of people it is
        AnimalLookRules look;        // `race.look`
        bool domestic = false;
        int herdMin = 1;
        int herdMax = 1;
        double commonality = 0.0;  // weight in this biome's wild animals, 0 if it has none
        int64_t adultAgeSeconds = 0;
        double lifeExpectancyDays = 0.0;
        bool predator = false;       // N5: hunts when hungry
        bool tusker = false;         // `race.manhunterOnDamage`
        int roarSteps = 0;           // `race.roarSteps` (ours): how long it stands and roars at a person before it charges
        bool pounces = false;        // it has a `pounce` block: springs the last metres (FighterSystem::spring)
        double nuzzleHours = 0.0;    // `race.nuzzleMtbHours`: hours between its visits to people to be petted, on average; 0 never
        // Burrowing (`burrow` block, all ours: RimWorld has no burrowers): steps of the Burrow and Emerge clips, the
        // longest tunnel, the wait above ground before the next; metres a step under the ground; the enemy must be at
        // least `minDistance` off for it to dig in, and it comes up within `emergeDistance`; the burst as it comes up.
        bool burrower = false;
        bool fisher = false;   // `race.fisher` (ours)
        bool omnivore = false;
        int range = -1;        // its number in the WildlifeSystem
        bool tracker = false;  // `race.tracker` (ours): finds paths to its enemies and breaks doors and walls in its way
        int diveSteps = 60;
        int emergeSteps = 48;
        int maxUnderSteps = 900;
        int burrowCooldown = 450;
        float underSpeed = 0.15f;
        float burrowMinDistance = 10.0f;
        float emergeDistance = 1.5f;
        float burstRadius = 1.8f;
        float burstDamage = 0.0f;
        DefId burstType;
        std::vector<Stage> stages;
    };

    const Kind* kindOf(Entity animal) const;
    float manhunterChance(const Kind& kind) const;
    int stageAt(const Kind& kind, int64_t ageSeconds) const;
    float capacity(const Kind& kind, int64_t ageSeconds) const;
    float foodFallPerSecond(const Kind& kind, int64_t ageSeconds) const;

    void think(Entity e);
    // Fights (AnimalFights.cpp).
    bool thinkFight(Entity e, Animal& a, const Kind& kind, int64_t now);
    bool startHunt(Entity e, Animal& a, const Kind& kind, Rng& rng);
    void startFlee(Entity e, Animal& a, const Kind& kind, float fromX, float fromY, Rng& rng, float speedShare = 1.0f,
                   float distance = 0.0f, int legs = 0);
    void beginChase(Entity e, Animal& a, const Kind& kind, Entity enemy, AnimalTemper temper, int64_t chaseUntil);
    bool chaseStep(Entity e, Animal& a, const Kind& kind, int64_t now);
    void goRound(Entity e, Animal& a, const Kind& kind, int64_t now, Entity enemy);
    bool feastStep(Entity e, Animal& a, const Kind& kind, int64_t now);
    bool startDive(Entity e, Animal& a, const Kind& kind, float enemyDistance, int64_t now);
    bool trackChase(Entity e, Animal& a, const Kind& kind, Entity enemy, int64_t now);
    bool searchStep(Entity e, Animal& a, const Kind& kind, int64_t now);
    bool sendTrack(Entity animal, CellPos cell, TrackTask task);
    bool askTrack(Entity e, InsectTrack& t, CellPos goal, int64_t now);
    void takeTrack(Entity e, Animal& a, const Kind& kind, InsectTrack& t, float speedShare, AnimalMode mode);
    void dropTrack(Entity e);
    Entity shutDoorAt(CellPos c) const;
    Entity wallBetween(Entity e, CellPos goal, CellPos& stand) const;
    void burrowStep(Entity e, Animal& a, const Kind& kind, int64_t now);
    void emerge(Entity e, Animal& a, const Kind& kind, int64_t now);
    Entity nearestColonist(Entity e, float range) const;
    bool walkAt(Entity e, Animal& a, const Kind& kind, float x, float y, float speedShare, AnimalMode mode);
    float meatNutritionOf(Entity corpse) const;
    // Tame animals (AnimalCare.cpp).
    void decideTamed(Entity e, Animal& a, const Kind& kind, Rng& rng);
    bool tamedMayStand(const AnimalCare* care, CellPos cell) const;
    // Obedience: walks to the nearest drafted colonist; false if none is near.
    bool followDrafted(Entity e, Animal& a, const Kind& kind, AnimalCare& care);
    bool findTamedFood(Entity e, Animal& a, const Kind& kind, const AnimalCare& care, Rng& rng, CellPos& out,
                       bool& isItem, bool& blocked) const;
    Entity edibleItemAt(Entity animal, CellPos cell) const;
    bool walkOrPath(Entity e, Animal& a, const Kind& kind, AnimalCare& care, CellPos goal, AnimalMode mode);
    bool pollPath(Entity e, Animal& a, const Kind& kind, AnimalCare& care);
    // A tame animal that wants to sleep or rest heads for its animal bed: true while it is on its way (or waiting for the path).
    bool walkToBed(Entity e, Animal& a, const Kind& kind, int64_t now);
    // Whether a tame animal stands on its own animal bed.
    bool onOwnBed(Entity e) const;
    void cancelPath(AnimalCare& care);
    void finishEatingItem(Entity e, Animal& a, const Kind& kind);
    void starveCheck(Entity e, Animal& a, const Kind& kind, AnimalCare& care);
    void begin(Entity e, Animal& a, const Kind& kind);
    // `strolled`: it has just walked somewhere for no reason, so it stands a while before it does that again.
    void decide(Entity e, Animal& a, const Kind& kind, Rng& rng, bool strolled = false);
    bool walkTo(Entity e, Animal& a, const Kind& kind, float x, float y, AnimalMode mode);
    // Standing in a building or rock (it got past its last wall and stopped there, or the thing was put where it slept): no
    // walk of its own starts from there, so it goes straight to the nearest free cell. False when it stands free.
    bool walkOutOfSolid(Entity e, Animal& a, const Kind& kind);
    bool findFood(Entity e, const Kind& kind, Rng& rng, CellPos& out) const;
    bool tryLeave(Entity e, Animal& a, const Kind& kind, Rng& rng);
    void finishEating(Entity e, Animal& a, const Kind& kind);
    bool sleepNow(const Kind& kind, const Animal& a, int64_t now) const;
    int64_t sleepEnd(const Kind& kind, const Animal& a, int64_t now) const;
    void hourly(int64_t now);
    int pickKind(Rng& rng) const;
    // Places a group of `kind` round `centre`; returns the weight placed (body sizes).
    float placeGroup(int kind, CellPos centre, Rng& rng, bool adultsOnly, bool entering, int countOverride = 0,
                     std::vector<Entity>* placed = nullptr, int64_t stayFor = -1);
    bool pickGroundCell(Rng& rng, bool clearOfColonists, CellPos& out) const;
    bool pickEdgeCell(Rng& rng, CellPos& out) const;
    const SpawnWish* wish_ = nullptr;
    void rebuildLeaders();
    // Animal ways (AnimalWays.cpp).
    float walkPace(const Kind& kind, const Animal& a, float distance, float food, float cap) const;
    // The nearest cell for which `want` is true that the animal can walk to within `radius` cells, and the way there.
    bool searchNear(Entity e, int radius, const std::function<bool(CellPos)>& want, std::vector<CellPos>& route) const;
    void walkRoute(Entity e, Animal& a, const Kind& kind, std::vector<CellPos> route, float metresPerStep, AnimalMode mode);
    bool bankCell(CellPos c) const;
    bool startDrink(Entity e, Animal& a, const Kind& kind, Rng& rng);
    void faceToward(Entity e, float x, float y);
    void standSideOn(Entity e, float x, float y);
    void lookUp(Entity e, Animal& a, float x, float y, int64_t seconds);
    void callHerd(Entity leader, const Animal& a);
    int herdPlace(Entity e, const Kind& kind, const Animal& a, float& dx, float& dy) const;  // returns the followers
    // Size and movement (AnimalBodies.cpp).
    void readBody(const Def& def, Kind& kind) const;
    float grownScale(Entity animal, const Kind& kind) const;
    float herdGap(const Kind& kind) const;
    float herdReach(const Kind& kind, int members) const;
    bool roomAt(Entity e, const Kind& kind, float x, float y) const;
    bool wayFits(Entity e, float x0, float y0, float x1, float y1, int level, bool alsoNarrow) const;
    bool flockSpot(Entity e, const Kind& kind, Rng& rng, float& dx, float& dy) const;
    void notice();
    Entity nuzzleFriend(Entity e) const;
    bool walkToFriend(Entity e, Animal& a, const Kind& kind);
    bool startNuzzle(Entity e, Animal& a, const Kind& kind, Rng& rng);
    bool nuzzleStep(Entity e, Animal& a, const Kind& kind, int64_t now);
    bool stalkStep(Entity e, Animal& a, const Kind& kind, int64_t now);
    void callPack(Entity e, const Animal& a, const Kind& kind, Entity prey, int64_t until);
    int packSize(Entity e, const Animal& a) const;
    // Wildlife (AnimalRange.cpp).
    void rangeHour(int64_t now);
    void rangeGroups(int64_t now, int season, const std::vector<int>& onMap);
    void rangeBirths(int64_t now, int season);
    double rangeShare(const Kind& kind, int season) const;
    double stayHours() const;
    void addUnrest(float x, float y, int amount);
    void noteUnrest();
    void fadeUnrest();
    int unrestLimit(const Kind& kind) const;
    void startTrek(Entity leader, CellPos to, TrekWhy why);
    bool trekStep(Entity e, Animal& a, const Kind& kind, Rng& rng);
    // What a leader or a loner does about a place that doesn't suit it. True if it set off.
    bool moveOn(Entity e, Animal& a, const Kind& kind, Rng& rng, float cap);
    bool calmerGround(Entity e, const Kind& kind, Rng& rng, float radius, bool grazing, CellPos& out) const;
    int grazingAround(CellPos c) const;
    bool farWater(Entity e, Rng& rng, CellPos& out) const;
    bool fieldNear(Entity e, const Kind& kind, CellPos& out) const;
    bool mayRaidFields() const;
    bool startCarrion(Entity e, Animal& a, const Kind& kind, int64_t now);
    bool startTrail(Entity e, Animal& a, const Kind& kind, int64_t now);
    float mealOf(CellPos c, bool raider) const;

    Things& things_;
    Map& map_;
    Plants& plants_;
    HealthSystem& health_;
    const DefDatabase& defs_;
    const GameTime& time_;
    uint64_t seed_;
    AnimalRules rules_;
    Rng rng_;                       // populate and the hourly count; each animal's decisions use their own stream
    AnimalSaved saved_;
    std::vector<Kind> kinds_;
    std::vector<int> kindOfDef_;    // by DefId.value: index into kinds_, or -1
    std::vector<float> nutrition_;  // by DefId.value: what a plant gives when eaten, 0 if animals leave it alone
    double totalCommonality_ = 0.0;
    float density_ = 0.0f;          // the biome's animalDensity
    bool hasBiome_ = false;
    std::vector<Event>* events_ = nullptr;
    bool peace_ = false;
    Husbandry* husbandry_ = nullptr;
    Fire* fire_ = nullptr;
    void panic(Entity animal);
    Pathfinder* pathfinder_ = nullptr;
    MeleeSystem* melee_ = nullptr;
    CombatSystem* combat_ = nullptr;
    FighterSystem* fighters_ = nullptr;
    ThrowSystem* thrown_ = nullptr;
    WildlifeSystem* wildlife_ = nullptr;
    std::function<bool(Entity)> female_;
    const Farming* fields_ = nullptr;
    std::function<float(CellPos, float)> fish_;
    std::vector<float> cropMeal_;   // by DefId.value: what an animal gets from a ripe food crop, 0 for other plants
    uint64_t dives_ = 0;
    uint64_t emergences_ = 0;
    std::vector<float> noise_;      // by DefId.value: a weapon's own `noiseRadius`, 0 for none
    mutable std::vector<uint8_t> searchFrom_;  // scratch of searchNear: the step each cell was reached by, 0 unseen
    mutable std::vector<int> searchQueue_;
    std::vector<Entity> burning_;   // scratch: animals alight
    std::vector<Entity> due_;       // scratch: animals to decide this step, in id order
    mutable std::unordered_map<uint32_t, float> scales_;  // this hour's drawn sizes
    mutable int64_t scalesHour_ = -1;
    std::unordered_map<uint32_t, Entity> leaders_;  // scratch: herd id to its leader, rebuilt when needed
};

}  // namespace colony
