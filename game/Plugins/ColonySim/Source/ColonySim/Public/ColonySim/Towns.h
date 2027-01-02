#pragma once

// Town and city people (the towns plan's AI phases T0 to T9). See docs/design/town-ai.md.
//
// A town is a faction's settlement that works like a colony: its people own their buildings and stock (T0), eat,
// sleep and relax on a timetable (T1), work the farms, kitchens and benches (T2) to keep the town's standing orders
// (T3), each in a role, guards on shifts (T4), trade from what is really in the stores (T5), defend themselves on an
// alarm (T6), keep living while the player is away (T7), replace their dead or fall to ruins (T8), and rebuild and
// grow (T9).
//
// The town brain is plain data plus rules: it does not touch the thing registry. It plans every resident's hour
// (`TownAssignment`: what to do and where) and, for a town the player is not on (or for background people in the
// city), it also works out what that hour did: food eaten, crops grown, meals cooked, injuries healed. On the
// player's map the real pawns carry out the plan and report back (stock taken and added, deaths, hostiles seen).
// Everything is deterministic: each town has its own random stream from the seed.

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace colony {

// What a town building or area is for, from its preset (TownRules `presets`) or its layout zone.
enum class TownSiteKind : uint8_t {
    Seat,         // the town hall: the leader, the council, the town's silver
    Housing,      // apartments and cottages
    Barracks,     // guards' beds
    Mess,         // kitchen and dining
    Clinic,       // the doctor's
    Storage,      // warehouse
    ColdStore,    // food store
    Workshop,     // benches: components, gear
    Lab,          // medicine, research (flex plot)
    Refinery,     // chemfuel (flex plot)
    Power,        // power station
    Barn,         // animals
    Hydroponics,  // indoor crops
    Trade,        // the trade post
    Gate,         // gatehouse: a guard post, shut on alarm
    Tower,        // wall tower: a guard post
    Recreation,   // bar, rec hall
    Field,        // a crop field (layout zone)
    Square,       // the town square (relaxing, market)
    Yard,         // an empty home plot: where the town grows (T9)
    Shed,         // open shelter on posts: timber, carts, washing
    Landing,      // where flyers come down in a town in the air
    Count
};

// A resident's job in the town (T4).
enum class TownRole : uint8_t { Leader, Trader, Guard, Doctor, Cook, Farmer, Crafter, Hauler, Count };

// What a resident is doing this hour.
enum class TownActivity : uint8_t {
    Idle,       // nothing to do
    Sleep,      // in their bed (or on the ground without one)
    Eat,        // at the mess
    Relax,      // square, bar, rec hall
    Work,       // the task below
    GuardPost,  // on shift at a post
    Shelter,    // alarm: indoors
    Defend,     // alarm: a guard at a post, fighting
    Firefight,  // putting out a burning building
    Dead,
};

// The work a resident does in a Work hour (T2).
enum class TownTask : uint8_t { None, Sow, Harvest, Haul, Cook, Craft, Tend, Repair, Build, Trade, Lead };

// The town's state of alert (T6).
enum class TownAlarm : uint8_t { Calm, Alarm };

const char* townSiteKindName(TownSiteKind kind);
const char* townRoleName(TownRole role);
const char* townActivityName(TownActivity activity);
const char* townTaskName(TownTask task);
bool townSiteKindFromName(const std::string& name, TownSiteKind& out);
bool townRoleFromName(const std::string& name, TownRole& out);
bool townTaskFromName(const std::string& name, TownTask& out);

// The skills the town brain uses, as the Skills defs name them.
enum class TownSkill : uint8_t { Plants, Cooking, Medicine, Crafting, Construction, Shooting, Social, Count };
const char* townSkillName(TownSkill skill);

// A standing order (T3): keep `keep` of `thing` in the stores. With a recipe, workers at a site of kind `at` make
// it; without one the trader buys it (T5).
struct TownOrder {
    std::string thing;
    int keep = 0;
    std::string recipe;
    TownSiteKind at = TownSiteKind::Workshop;
    std::string preset;  // the building it is made in (a smithy, a tailor's), empty: any of the kind
};

// One preset building as the town sees it (TownRules `presets`).
struct TownPresetInfo {
    TownSiteKind kind = TownSiteKind::Housing;
    int beds = 0;
    int guardPosts = 0;
    std::string blueprint;                 // data/blueprints/<name>.json: the real building, where its plot fits it
    bool open = false;                     // a roof on posts: no walls, no door, nothing put in it but what its plan says
    float buildWork = 0.0f;                // game seconds of construction to put it back up (T9)
    std::map<std::string, int> buildCost;  // materials to put it back up
};

// How many residents get a role (T4): `min` first, then `share` of the rest, never over `max` (0 = no cap).
struct TownRoleShare {
    TownRole role = TownRole::Hauler;
    int min = 0;
    int max = 0;
    float share = 0.0f;
    TownSkill skill = TownSkill::Crafting;
    std::vector<TownTask> tasks;  // what the role works at, first that has something to do
};

// All the numbers. Needs, schedule, skills, healing, trade and goodwill come from the defs the colony uses
// (NeedRules, JoyRules, RecreationRules, BillRules, HealthRules, TradeRules, FactionRules); the rest is TownRules.
struct COLONY_API TownRules {
    // NeedRules
    double foodPerDay = 1.6;
    double foodSeekBelow = 0.3;
    double hungryBelow = 0.25;
    double ravenousBelow = 0.125;
    double hungryFallFactor = 0.5;
    double ravenousFallFactor = 0.25;
    double malnutritionPerDay = 0.48;
    double restFallPerDay = 0.6;
    double restGainPerDay = 1.5;
    double restGroundFactor = 0.8;
    double exhaustedPerformance = 0.75;
    int sleepFromHour = 22;
    int sleepToHour = 5;
    std::map<std::string, double> mealFactor;  // NeedRules food.nutritionFactor
    // JoyRules / RecreationRules
    int joyFromHour = 19;
    int joyToHour = 21;
    double joyFallHigh = 0.025;
    double joyFallMid = 0.0175;
    double joyFallLow = 0.01;
    double joySeekBelow = 0.35;
    double joyUntil = 0.95;
    double joyPerHour = 0.36;
    int dayFromHour = 6;  // crops grow from here to before dayToHour
    int dayToHour = 19;
    // BillRules
    double skillSpeedBase = 0.6;
    double skillSpeedPerLevel = 0.05;
    // HealthRules: a tended resident heals healPerSecond of the missing share a real second, double asleep
    double healPerRealSecond = 0.001;
    double healAsleepFactor = 2.0;
    // TradeRules / FactionRules
    double townSellsAt = 1.4;  // TradeRules colonyBuysAt: the player pays this times market value
    double townBuysAt = 0.6;   // TradeRules colonySellsAt
    int hostileAtOrBelow = -75;
    int residentKilledGoodwill = -25;
    // TownRules (ours)
    double workShare = 0.75;
    double haulKgPerHour = 300.0;
    double repairPerHour = 0.25;
    double tendSeconds = 600.0;
    double startNeeds = 0.8;
    float startFill = 0.8f;
    std::array<double, 2> arrivalEveryDays{{2.0, 3.0}};
    double alarmClearHours = 2.0;
    int guardShiftStartHour = 6;
    int guardShiftHours = 12;
    int firefighters = 3;
    double growAfterFullDays = 10.0;
    std::string growPreset = "18_cottage";
    std::array<int, 2> startSkill{{3, 10}};
    std::vector<int> bells;
    std::map<std::string, TownPresetInfo> presets;
    std::map<std::string, std::string> crops;          // layout crop name -> Plant def
    std::map<std::string, double> sitePlantFertility;  // site kind name -> fertility (Hydroponics 2.8)
    std::map<std::string, int> hydroponicsCells;       // preset -> growing cells inside
    std::vector<TownRoleShare> roles;
    std::map<std::string, std::vector<TownOrder>> orders;          // by template
    std::map<std::string, std::vector<TownOrder>> presetOrders;    // what a town with such a building makes there
    std::map<std::string, std::map<std::string, int>> startStock;  // by template
    std::vector<TownSiteKind> rebuildOrder;
    // Stamping a town on a map (towns step 2)
    std::map<std::string, std::vector<std::string>> roadFloors;  // layout road kind -> floor defs, first that exists
    std::string squareFloor = "Flagstone";
    std::string wallStuff = "BlocksGranite";
    std::string furnitureStuff = "Steel";
    std::map<std::string, std::vector<std::string>> furnish;  // site kind name -> things put inside
    int hostileCheckSeconds = 60;
    std::map<std::string, int> hoursLater;  // the TownLife def's: by style, how many hours later its people's day runs
    // Real jobs (towns step 3): Work tab priorities by role name (roles not listed stay brain-run), the ones every
    // worker has, and the work type of each planned task.
    std::map<std::string, std::map<std::string, int>> roleWork;
    std::map<std::string, int> alwaysWork;
    std::map<std::string, std::string> taskWork;
    // Towns on the world (towns step 4).
    int worldTownsMin = 5;
    int worldTownsMax = 10;
    int worldMinApart = 4;
    std::map<std::string, std::vector<std::string>> worldLayouts;  // faction tech level -> layout defs
    std::vector<std::string> worldHilliness;
    std::string debugFaction = "FrayCompact";

    static TownRules read(const DefDatabase& defs);
    const TownRoleShare* role(TownRole r) const;
};

// On a real thing (building, bed, furniture) a town owns (T0): the colony's pawns leave it alone. Rebuilt from the
// town brain's ownership list when a save loads.
struct TownOwned {
    uint32_t town = 0;
};

// A crop planting on a field: `cells` sown together, growing together.
struct TownCrop {
    int cells = 0;
    double growth = 0.0;  // 0 to 1 (ripe)
};

// A building or area the town owns (T0).
struct TownSite {
    uint32_t id = 0;
    std::string plot;    // layout plot or zone id
    std::string preset;  // preset building, empty for areas
    TownSiteKind kind = TownSiteKind::Housing;
    int x = 0, y = 0, w = 1, h = 1;  // metres in the town's layout
    std::string facing;              // N, E, S or W: the side with the front door
    int beds = 0;
    int guardPosts = 0;
    float hp = 1.0f;  // share of hit points left
    bool destroyed = false;
    bool burning = false;
    float buildLeft = 0.0f;  // game seconds of work left to rebuild or build it (T9)
    bool materialsIn = false;
    // Fields and hydroponics
    std::string plant;
    int cells = 0;
    double fertility = 1.0;
    std::vector<TownCrop> crops;
    std::map<std::string, int> loose;  // harvested, waiting to be hauled

    float cx() const { return static_cast<float>(x) + static_cast<float>(w) * 0.5f; }
    float cy() const { return static_cast<float>(y) + static_cast<float>(h) * 0.5f; }
    int sown() const;
};

// This hour's plan for one resident.
struct TownAssignment {
    TownActivity activity = TownActivity::Idle;
    TownTask task = TownTask::None;
    uint32_t site = 0;  // where (0 = nowhere in particular, e.g. on the wall patrol)
    std::string thing;  // the recipe for Cook and Craft
    int post = -1;      // guard post index
};

// One town person.
struct TownResident {
    uint32_t id = 0;
    uint64_t pawn = 0;  // the real pawn on the map (Entity bits), 0 while the town is away
    TownRole role = TownRole::Hauler;
    std::array<int, static_cast<size_t>(TownSkill::Count)> skills{};
    float food = 0.8f, rest = 0.8f, joy = 0.6f;
    float malnutrition = 0.0f;
    float injury = 0.0f;  // share of health missing
    bool tended = true;   // injuries patched by a doctor (they only heal tended)
    bool alive = true;
    bool background = false;  // city crowd: always worked out by the brain, even on the player's map
    uint32_t bed = 0;
    int shift = 0;  // guards: 0 day shift, 1 night shift
    TownAssignment now;
    double progress = 0.0;  // game seconds of work carried into the next hour
    // On the map: the plan last handed to the pawn (so a loaded game hands out nothing twice).
    TownActivity shownActivity = TownActivity::Idle;
    uint32_t shownSite = 0;

    int skill(TownSkill s) const { return skills[static_cast<size_t>(s)]; }
};

// A guard post (T4, T6): a gate, a tower, the hall's guard room or the wall patrol (site 0).
struct TownPost {
    uint32_t site = 0;
    int priority = 0;  // lower is filled first
};

enum class TownEventKind : uint8_t {
    Bell,             // shift bell (T4)
    AlarmRaised,      // T6
    AllClear,         // T6
    TurnedHostile,    // T6: the colony attacked the town; `amount` is the goodwill change
    ResidentDied,     // T8
    ResidentArrived,  // T8
    RoleChanged,      // T4
    TownRuined,       // T8: everyone dead
    SiteRebuilt,      // T9
    TownGrew,         // T9: a yard got a new house
    OrderShort,       // T3: an order's ingredients ran out; the trader wants them (T5)
    Starving,         // T1
};

struct TownEvent {
    TownEventKind kind = TownEventKind::Bell;
    uint32_t town = 0;
    uint32_t resident = 0;
    uint32_t site = 0;
    std::string thing;
    int amount = 0;
};

// The spec the town planner (towns step 2) hands the brain.
struct TownSpec {
    std::string name;
    std::string faction;
    std::string templateId;
    std::vector<TownSite> sites;  // ids are given by the brain
    int residents = -1;           // -1: beds x startFill
    int people = 0;               // most who live here, however many beds its houses have; 0: no such limit
    uint64_t seed = 0;
};

// Something the town sells (T5).
struct TownOffer {
    std::string thing;
    int count = 0;
    int priceEach = 0;  // silver the player pays for one
};

// A piece of the town that was broken, burnt or carried off: what stood where, until its people have put it back
// (SimTownLife.cpp).
struct TownLost {
    std::string thing;
    std::string stuff;   // empty: made of nothing in particular
    int x = 0, y = 0;    // the map cell of its corner
    int rotation = 0;
    bool gun = false;    // it was one of the town's own guns (Rigged)
    int level = 0;       // the map level of that cell: the town's own, or an upper storey of a house
};

struct Town {
    uint32_t id = 0;
    std::string name, faction, templateId;
    bool live = false;  // the player is on its map: real pawns do the work (T7)
    TownAlarm alarm = TownAlarm::Calm;
    int64_t startledUntil = -1;  // a shot was heard: nobody is out at a chore before this game second (TownLife.h)
    double quietHours = 0.0;
    bool hostile = false;  // the town fights the colony
    bool ruined = false;
    int64_t hour = 0;  // hours the town has lived (its clock)
    double nextArrivalHour = 0.0;
    double fullHours = 0.0;  // hours with every bed taken and food over its order (T9 growth)
    std::vector<TownSite> sites;
    std::vector<TownResident> residents;
    std::vector<TownPost> posts;
    std::map<std::string, int> stock;  // everything in its stores, silver too
    std::vector<TownOrder> orders;
    uint64_t rngState = 0, rngInc = 0;
    // On a map (Sim::stampTown): the cell of the layout's (0, 0), and the trade visit its people belong to.
    bool onMap = false;
    int mapX = 0, mapY = 0;
    int mapLevel = 0;  // Map::kSkyLevel for a town on a floating island, 0 on the land
    int mapW = 0, mapH = 0;  // the town's whole rectangle on the map (its wall), from mapX, mapY
    uint32_t visit = 0;
    // A town planned by a faction's style (TownGen.h, TownDress.h): its look comes from these.
    std::string style;
    uint64_t styleSeed = 0;
    int wallX = 0, wallY = 0, wallW = 0, wallH = 0;  // the town wall in the layout; no size: none
    std::map<std::string, int> offered;  // the trader's stock as last set from the stores (T5)
    int offeredSilver = 0;
    uint32_t nextResident = 1;
    uint32_t nextSite = 1;
    // Repairs on a map (SimTownLife.cpp): what is gone, and the goods its builders are waiting for.
    std::vector<TownLost> lost;
    std::map<std::string, int> needs;
    // Nobody of the colony on its map since (game second; -1: somebody is), and the second it stopped being acted out and
    // went on as numbers alone (-1: it is acted out).
    int64_t emptySince = -1;
    int64_t asleepSince = -1;

    TownSite* site(uint32_t siteId);
    const TownSite* site(uint32_t siteId) const;
    TownResident* resident(uint32_t residentId);
    int alive() const;
    int freeBeds() const;
    int count(const std::string& thing) const;
};

class COLONY_API TownBrain {
public:
    explicit TownBrain(std::shared_ptr<const DefDatabase> defs);
    ~TownBrain();
    TownBrain(const TownBrain&) = delete;
    TownBrain& operator=(const TownBrain&) = delete;

    const TownRules& rules() const { return rules_; }
    const std::vector<Town>& towns() const { return towns_; }
    Town* town(uint32_t townId);
    const Town* town(uint32_t townId) const;

    // Makes a town from the planner's spec: residents, beds, roles, posts, orders and stock. Returns its id.
    uint32_t addTown(const TownSpec& spec, int64_t nowSeconds);

    // T0 ownership: real things (Entity bits) the town owns. The colony's lists skip them.
    void claim(uint32_t townId, uint64_t thing);
    void release(uint64_t thing);
    void startle(uint32_t townId, int64_t until);
    uint32_t ownerOf(uint64_t thing) const;  // 0: nobody's (the colony may use it)
    const std::map<uint64_t, uint32_t>& owned() const { return owned_; }
    bool colonyMayUse(uint64_t thing) const { return ownerOf(thing) == 0; }

    // Runs every town up to `nowSeconds`, one whole hour at a time.
    void advance(int64_t nowSeconds);
    // T7: the player arrives (live) or leaves. Arriving runs the hours the town missed first.
    void setLive(uint32_t townId, bool live, int64_t nowSeconds);
    // T7: runs `hours` of the town at once (the catch-up when the player comes back after a long time).
    void catchUp(uint32_t townId, int64_t hours);
    // Plans every resident's hour again now (after an alarm, a death or a fire).
    void replan(uint32_t townId);
    // The hour of the day its people live by: the clock's, later for a people of the night.
    int hourOfTown(const Town& t) const;

    // Reports from the map while the town is live.
    void reportHostiles(uint32_t townId, int seen);                 // T6: hostiles near or inside the town
    void reportAttackByColony(uint32_t townId);                     // T6: the colony hurt a resident or building
    void reportPeace(uint32_t townId);                              // the faction is not at war with the colony any more
    void reportDeath(uint32_t townId, uint32_t residentId);         // T8
    void reportInjury(uint32_t townId, uint32_t residentId, float share);
    void reportSiteDamage(uint32_t townId, uint32_t siteId, float hpShare, bool destroyed);
    void reportFire(uint32_t townId, uint32_t siteId, bool burning);
    void addStock(uint32_t townId, const std::string& thing, int count);
    int takeStock(uint32_t townId, const std::string& thing, int count);  // returns how many were there

    // T5 trade from real stock. Offers list what the town can spare: everything over its orders' keep (and all of
    // what no order keeps), priced at market value x townSellsAt.
    std::vector<TownOffer> offers(uint32_t townId) const;
    // What the town wants: order deficits with no recipe or short of ingredients, and rebuild materials.
    std::map<std::string, int> wants(uint32_t townId) const;
    int buyPrice(const std::string& thing) const;   // the player pays this for one
    int sellPrice(const std::string& thing) const;  // the town pays this for one
    // The player buys: moves the goods out of the town's stores and its silver in. Returns how many were bought
    // (0 if the town is hostile or the player's silver is short).
    int buyFromTown(uint32_t townId, const std::string& thing, int count, int& silver);
    // The player sells: the town pays from its own silver. Returns how many it took.
    int sellToTown(uint32_t townId, const std::string& thing, int count, int& silver);

    std::vector<TownEvent> takeEvents();

    // Saves and loads every town (a JSON text; the save file will hold it as its own section).
    std::string saveText() const;
    bool loadText(const std::string& text, std::string& error);

    // Builds a TownSpec from a layout file (towns/plan layouts JSON): plots, fields, square, yards, wall towers.
    TownSpec specFromLayout(const std::string& layoutText, uint64_t seed, std::string& error) const;

private:
    struct Items;
    struct Recipes;

    void stepHour(Town& t);
    void planHour(Town& t);
    void resolveHour(Town& t, bool all);
    void assignRoles(Town& t);
    void assignBeds(Town& t);
    void buildPosts(Town& t);
    TownResident makeResident(Town& t);
    void killResident(Town& t, TownResident& r);
    void arrivals(Town& t);
    void growTown(Town& t);
    void raiseAlarm(Town& t);
    bool hasWork(const Town& t, const TownResident& r, TownTask task, TownAssignment& out) const;
    void doWork(Town& t, TownResident& r, double seconds);
    bool craftOnce(Town& t, const std::string& recipe);
    bool canCraft(const Town& t, const std::string& recipe) const;
    bool eat(Town& t, TownResident& r);
    bool hasFood(const Town& t) const;
    double workSpeed(const TownResident& r, TownSkill s) const;
    uint32_t nearestSite(const Town& t, float x, float y, TownSiteKind kind, const std::string& preset = {}) const;
    void here(const Town& t, const TownResident& r, float& x, float& y) const;
    int keepOf(const Town& t, const std::string& thing) const;
    uint32_t nextRandom(Town& t, uint32_t bound);
    void emit(TownEventKind kind, const Town& t, uint32_t resident = 0, uint32_t site = 0, const std::string& thing = {},
              int amount = 0);

    std::shared_ptr<const DefDatabase> defs_;
    TownRules rules_;
    std::unique_ptr<Items> items_;
    std::unique_ptr<Recipes> recipes_;
    std::vector<Town> towns_;
    std::map<uint64_t, uint32_t> owned_;
    std::vector<TownEvent> events_;
    int64_t lastSeconds_ = 0;
};

}  // namespace colony
