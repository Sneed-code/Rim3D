#include "ColonySim/Captives.h"
#include "ColonySim/Blizzard.h"
#include "ColonySim/FrostNova.h"
#include "ColonySim/Waves.h"
#include "ColonySim/Save.h"
#include "ColonySim/MountCalls.h"
#include "ColonySim/Attendants.h"
#include "ColonySim/Magnet.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/MechMoves.h"
#include "ColonySim/MechWarfare.h"
#include "ColonySim/ShieldBelt.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Pools.h"
#include "ColonySim/Procgen.h"

#include "ColonySim/Genes.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Arena.h"
#include "ColonySim/CityDamage.h"
#include "ColonySim/CityLife.h"
#include "ColonySim/Areas.h"
#include "ColonySim/Landing.h"
#include "ColonySim/Aircraft.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Breeding.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Bills.h"
#include "ColonySim/EggLaying.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Artillery.h"
#include "ColonySim/Dread.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Allies.h"
#include "ColonySim/Commander.h"
#include "ColonySim/Commands.h"
#include "ColonySim/DangerMap.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Economy.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Doors.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Wires.h"
#include "ColonySim/Binders.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Power.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Disasters.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/LairLife.h"
#include "ColonySim/Mounds.h"
#include "ColonySim/NatureEvents.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Gatherings.h"
#include "ColonySim/GearChoice.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Squads.h"
#include "ColonySim/Filth.h"
#include "ColonySim/BaseWear.h"
#include "ColonySim/Grime.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Haunts.h"
#include "ColonySim/Rifts.h"
#include "ColonySim/Gaze.h"
#include "ColonySim/WallRun.h"
#include "ColonySim/Airdrop.h"
#include "ColonySim/Glide.h"
#include "ColonySim/WorkFlights.h"
#include "ColonySim/Nests.h"
#include "ColonySim/Customs.h"
#include "ColonySim/Caller.h"
#include "ColonySim/Gas.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Health.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sites.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Weather.h"
#include "ColonySim/Wildlife.h"
#include "ColonySim/Convoys.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/Windows.h"
#include "ColonySim/DeepResources.h"
#include "ColonySim/Designations.h"
#include "ColonySim/RoofCollapse.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/GlassHouses.h"
#include "ColonySim/RoomStats.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/JobTitles.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Boats.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Spoilage.h"
#include "ColonySim/Crafting.h"
#include "ColonySim/Repair.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Inspirations.h"
#include "ColonySim/Trains.h"
#include "ColonySim/Travel.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Medicine.h"
#include "ColonySim/Surgery.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Ship.h"
#include "ColonySim/Starship.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/TransportPods.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Outland.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Social.h"
#include "ColonySim/Research.h"
#include "ColonySim/Abilities.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Frost.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/Volcano.h"
#include "ColonySim/Gravity.h"
#include "ColonySim/Portals.h"
#include "ColonySim/Surge.h"
#include "ColonySim/Meteors.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Spares.h"
#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/TakeCover.h"
#include "ColonySim/Executions.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Patch.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Trade.h"
#include "ColonySim/StockKeeper.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Topple.h"
#include "ColonySim/Version.h"
#include "ColonySim/Zones.h"

#include <functional>
#include <algorithm>
#include <array>
#include <unordered_map>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

// The sim builds without exceptions, so the JSON library must not throw.
#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include "nlohmann/json.hpp"

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
using SaveJson = nlohmann::ordered_json;

constexpr char kSaveMagic[8] = {'R', 'I', 'M', '3', 'D', 'S', 'A', 'V'};
constexpr size_t kSaveMagicSize = sizeof kSaveMagic;
// The file format. Formats 2 to 19 each added something to one long layout, so two tasks that
// added state at once fought over the next number. Format 20 (S7) splits the save into named
// sections, each with its own version (see `saveSections`): a task that adds or changes state
// bumps or adds its own section and never this number. Older formats still load (the archive's
// version() says which one a file is; docs/design/saves.md lists what each added):
// 2: S3's path queue, pathBudget, a hauler's path ticket; 3: S4's pawn velocity; 4: C8's scenario
// and colonists; 5: F1's pawn health; 6: C1's jobs, work priorities and zones; 7: U9's direct
// control; 8: C6's needs, schedules, bed owners, the eating job's chair; 9: C2's plants; 10: C4's
// building plans, frames and deconstruct marks, a job's site and progress; 11: C9's mood; 12: F2's
// posture, gear, triggers and projectiles; 13: C5's door states; 14: C3's rock layer,
// designations; 15: F4's factions and fighters; 16: A3's pawn looks; 17: F5's magazines,
// reloading, a fighter's reaction and dodge times; 18: C7's bills and the bill job; 19: U10's
// hands-on jobs; 20: S7's sections and commands by name.
constexpr uint32_t kSaveFormatVersion = 20;
constexpr uint32_t kSaveSectionsFormat = 20;
// What sectionVersion() says while reading a format 6 to 19 file: their layout is every
// section's version 1.
constexpr uint32_t kSaveLegacySectionVersion = 1;
constexpr uint32_t kSaveOldestFormat = 6;
constexpr const char* kSaveFormatName = "rim3d-save";
constexpr const char* kSaveThingsKind = "Things";
constexpr const char* kSaveWorkTypesKind = "WorkTypes";

uint64_t saveChecksum(const uint8_t* data, size_t size) {
    StateHasher h;
    h.add(static_cast<uint64_t>(size));
    size_t i = 0;
    for (; i + 8 <= size; i += 8) {
        uint64_t word = 0;
        for (size_t k = 0; k < 8; ++k) {
            word |= static_cast<uint64_t>(data[i + k]) << (8 * k);
        }
        h.add(word);
    }
    uint64_t tail = 0;
    for (size_t k = 0; i + k < size; ++k) {
        tail |= static_cast<uint64_t>(data[i + k]) << (8 * k);
    }
    h.add(tail);
    return h.value();
}

// What the save holds, as plain values. The three archives below (binary write, binary read,
// JSON write) all walk it with the same `saveXxx(ar, value)` functions, so the file layout and
// the JSON dump can't drift apart.
struct SaveThing {
    std::string def;  // defName of a Things def
    ThingCategory category = ThingCategory::Item;
};

// A pawn's health as saved: the primary state of `Health` (what is derived is worked out again on
// loading), with the injuries' defs by name.
struct SaveInjury {
    uint16_t part = 0;
    std::string hediff;  // defName of a Hediffs def
    float severity = 0.0f;
    float tendQuality = -1.0f;
    float peak = 0.0f;  // health section 3 on
    int64_t infectAt = -1;  // health section 4 on
};

struct SaveDisease {  // health section 4 on
    std::string hediff;  // defName of a Hediffs def of class Disease
    float severity = 0.0f;
    float tendQuality = -1.0f;
    int64_t tendedUntil = 0;
    float tendTotal = 0.0f;
    int32_t part = -1;
};

struct SaveImmunity {  // health section 4 on
    std::string hediff;
    float level = 0.0f;
};

// Section "drugs" (Drugs.h): one record per pawn that has taken a drug or been given a policy.
struct SaveDrugEntry {
    std::string drug;
    bool forAddiction = true;
    bool forJoy = false;
    bool scheduled = false;
    float daysFrequency = 1.0f;
    float moodBelow = 1.01f;
    float joyBelow = 1.01f;
};
struct SaveDrugChemical {
    std::string chemical;  // Chemicals defName
    float tolerance = 0.0f;
    bool addicted = false;
    float need = 0.0f;
    float progress = 0.0f;
    bool armed = false;
};
struct SaveDrugDose {
    std::string drug;  // Things defName
    int64_t at = 0;
};
struct SaveDrugPawn {
    Entity pawn = kNoEntity;
    std::string policy;
    int64_t searchAfter = 0;
    int64_t bingeUntil = 0;        // section "drugs" version 2
    std::string bingeChemical;
    std::vector<SaveDrugEntry> edits;
    std::vector<SaveDrugChemical> chemicals;
    std::vector<SaveDrugDose> last;
};

struct SaveEnvironmentHediff {
    std::string hediff;  // defName of a Hediffs def of class Environment
    float severity = 0.0f;
};

struct SaveAddedPart {  // health section 4 on (H3)
    uint16_t part = 0;
    std::string hediff;  // defName of a Hediffs def of class AddedPart
};

struct SaveOperation {  // medicine section 2 on (H3)
    uint32_t id = 0;
    std::string recipe;  // defName of a surgery Recipes def
    uint16_t part = 0;
};

struct SaveOperations {
    uint32_t nextId = 1;
    std::vector<SaveOperation> list;
};

struct SaveHealth {
    bool protagonist = false;
    RestKind rest = RestKind::Ground;
    std::vector<SaveInjury> injuries;
    std::vector<MissingPart> missing;
    std::vector<SaveAddedPart> added;  // health section 4 on
    float bloodLoss = 0.0f;
    std::vector<SaveEnvironmentHediff> environment;  // health section 2 on
    std::vector<SaveDisease> diseases;               // health section 4 on
    std::vector<SaveImmunity> immunities;            // health section 4 on
    bool dead = false;
    DeathCause cause = DeathCause::None;
    bool downed = false;  // health section 5 on: with `dirty`, so a wound not yet worked out is still pending after a load
    bool dirty = false;
    int64_t bleedStoppedAt = -1;  // health section 7 on
    std::vector<int64_t> zoneHurtAt;  // health section 8 on (body-health.md part F)
    std::vector<float> zoneOverkill;  // health section 9 on: damage piled up past each zone's 0
};

// An item's rot and wear and what a meal was cooked from, by defName (section "spoilage").
struct SaveSpoilage {
    float rot = 0.0f;
    float decay = 0.0f;
    bool poisoned = false;
    std::vector<std::string> ingredients;  // Things defNames
};

// What is in a fish trap, by defName (section "waters").
struct SaveTrapCatch {
    std::vector<std::pair<std::string, int>> fish;
    double due = 0.0;
};

// A bill job's delivered ingredients, by defName.
struct SaveBillUsed {
    std::string def;  // Things defName
    int count = 0;
};

// A worker's job and memory, with the work type by defName (empty for none).
struct SaveWorker {
    Job job;
    std::string workType;
    std::vector<SaveBillUsed> used;  // the job's `used`, by name (format 18 on)
    std::vector<AvoidTarget> avoid;
};

// A "work here" order (ForcedWork), with its work type and preferred item by defName.
struct SaveForcedWork {
    CellPos anchor;
    std::string workType;
    std::string prefer;  // empty: none
    uint32_t growingZone = 0;
};

// A work building's bills, with the recipes by defName (format 18 on).
struct SaveBill {
    uint32_t id = 0;
    std::string recipe;  // Recipes defName
    BillMode mode = BillMode::Count;
    int count = 0;
    bool suspended = false;
    // Section "bills" version 2 (C14) and 3 (count stockpile); older saves have the defaults.
    int skillMin = 0;
    int skillMax = 20;
    float radius = 0.0f;
    uint32_t storeZone = 0;
    uint32_t countZone = 0;  // version 3
    int unpauseAt = 0;
    bool satisfied = false;
    std::vector<std::string> disallowed;  // Things defNames
    int ordered = 0;  // version 4: a Count bill's times last ordered
};

struct SaveBillList {
    uint32_t nextId = 1;
    std::vector<SaveBill> bills;
};

struct SaveWorkPriority {
    std::string workType;  // WorkTypes defName
    uint8_t priority = 0;
    bool disabled = false;
};

struct SaveWorkSettings {
    std::vector<SaveWorkPriority> entries;
};

// A blueprint or frame, with its stuff and materials by defName.
struct SaveMaterial {
    std::string item;  // Things defName
    int needed = 0;
    int have = 0;
};

struct SaveSite {
    ConstructionStage stage = ConstructionStage::Blueprint;
    std::string stuff;  // Things defName, empty for none
    CellPos origin;
    Rot4 rotation = Rot4::North;
    int sizeX = 1;
    int sizeY = 1;
    std::vector<SaveMaterial> materials;
    float workTotal = 0.0f;
    float workDone = 0.0f;
    std::string floor;  // a floor plan's Terrain floor defName, empty for a building ("construction" 2)
};

struct SaveMark {};  // a building marked for deconstruction

// A mortar shell in flight (section "artillery"): its defs by name.
struct SaveShell {
    std::string def;  // Projectiles def
    std::string gun;  // Things def
    ArtilleryShell s;
};

// A projectile as saved: its defs by name.
struct SaveProjectile {
    std::string def;     // Projectiles def
    std::string weapon;  // Things def
    Projectile p;
};

// F9's explosives (section "explosives"): a grenade in flight or lying with its fuse, a pawn's belt
// and throwing arm, and a pawn knocked down by a blast. Defs by name.
struct SaveGrenade {
    std::string def;   // Projectiles def
    std::string item;  // Things def it was thrown as, empty if none
    Grenade g;
};
struct SaveBeltStack {
    std::string item;  // Things def
    int count = 0;
};
struct SaveBelt {
    std::vector<SaveBeltStack> stacks;
};
// The interaction showing on a pawn (AN1), its def by name.
struct SaveTalking {
    std::string def;  // Interactions def
    Talking t;
};

struct SaveThrower {
    std::string item;  // Things def, empty if none
    Thrower t;
};

// A colonist's recreation, comfort and outdoors needs, with the activity of its recreation job by
// defName (section "recreation").
struct SaveJoy {
    Joy joy;
    std::string activity;  // RecreationActivities defName, empty without a recreation job
};

// What C15 keeps on a thing (section "apparel"): the stuff an item is made of and its quality, taint, a
// strip order, and a pawn's outfit.
struct SaveApparel {
    std::string stuff;  // Things defName, empty for none
    int quality = -1;   // -1: none (normal)
    bool tainted = false;
    bool stripMark = false;
    bool hasOutfit = false;
    uint32_t outfit = 0;
    int64_t nextCheck = 0;
    bool hasDurability = false;  // section version 2 on (docs/design/apparel-durability.md)
    float durability = 1.0f;
    bool hideGear = false;       // section version 3 on (docs/design/armour.md)
    bool hasDressing = false;
    Dressing dressing;
    bool hasBlocking = false;    // section version 4 on (docs/design/shields.md)
    Blocking blocking;
    std::vector<ClothMark> marks;  // section version 6 on (docs/design/cloth.md)
};

// What the repair system keeps on an item: the repair mark, the upgrade part ordered fitted and the parts fitted, by
// defName (section "repair", P4).
struct SaveRepair {
    bool marked = false;
    std::string order;  // Things defName, empty for none
    std::vector<std::string> parts;
};

// X2's resonance (section "resonance"): an attuned pawn and a cast under way, their powers by defName.
struct SaveAttunement {
    int level = 1;
    float strain = 0.0f;
    float focus = 0.0f;
    std::vector<std::string> powers;
};
struct SaveCasting {
    std::string power;
    Casting c;
};

// A body being moved by a clip (docs/design/body-motion.md). The clip goes by name.
struct SaveMotion {
    std::string clip;
    BodyMotion m;
};

struct SaveEntity {
    uint32_t id = 0;
    bool martial = false;  // not in the file: a martial art of theirs is under way, which may hold their clip still
    std::optional<SaveThing> thing;
    std::optional<Position> position;
    std::optional<Footprint> footprint;
    std::optional<StackCount> stack;
    std::optional<HitPoints> hitPoints;
    std::optional<Mover> mover;
    std::optional<Colonist> colonist;  // format 4 on
    std::optional<SaveHealth> health;  // format 5 on
    std::optional<SaveWorker> worker;
    std::optional<SaveWorkSettings> work;
    std::optional<Carrying> carrying;
    bool playerControlled = false;  // format 7 on
    std::optional<Needs> needs;        // format 8 on
    std::optional<Schedule> schedule;  // format 8 on
    std::optional<Bed> bed;            // format 8 on
    std::optional<SaveSite> site;           // format 10 on
    std::optional<std::string> builtOf;     // format 10 on: the stuff a building was made of
    std::optional<SaveMark> marked;         // format 10 on
    std::optional<Mood> mood;          // format 11 on
    std::optional<Posture> posture;    // format 12 on
    std::optional<Gear> gear;
    std::optional<EquippedBy> equippedBy;
    std::optional<Shooter> shooter;
    std::optional<SaveProjectile> projectile;
    std::optional<Door> door;          // format 13 on
    std::optional<Faction> faction;  // format 15 on
    std::optional<Fighter> fighter;  // format 15 on
    std::optional<Pounce> pounce;    // section "fighters" 7 (the remnant reaper's pounce)
    std::optional<Hunter> hunter;    // section "hunters" (a hunting monster's)
    std::optional<Suicide> suicide;  // section "fighters" 8 (the hunter-killer drone's fuse)
    std::optional<PawnLooks> looks;  // format 16 on
    std::optional<Magazine> magazine;  // format 17 on
    std::optional<WeaponAmmo> weaponAmmo;  // a launcher's rounds left (combat section 10)
    std::optional<SaveBillList> bills;      // format 18 on
    std::optional<PowerPart> power;         // section "power"
    std::optional<SaveJoy> joy;             // section "recreation"
    std::optional<Animal> animal;           // section "animals"
    std::optional<DefensePlan> defense;     // section "raids"
    std::optional<Raider> raider;           // section "raids"
    std::optional<Kidnapped> kidnapped;     // section "raids" 2 (F12)
    std::optional<AnimalCare> care;         // section "husbandry"
    std::optional<InsectTrack> track;       // section "mounds"
    std::optional<AnimalBreed> breed;       // section "breeding" (N4)
    std::optional<Hatching> hatching;       // section "breeding" (N4)
    std::optional<Young> young;             // section "breeding" version 3
    std::optional<Burning> burning;         // section "fire" (E4)
    std::optional<SaveSpoilage> spoilage;   // section "spoilage"
    std::optional<CorpseRot> corpse;        // section "corpses"
    std::optional<GaitState> gait;          // section "gait" (docs/design/gait.md)
    std::optional<SaveGrenade> grenade;     // section "explosives"
    std::optional<SaveBelt> belt;           // section "explosives"
    std::optional<SaveThrower> thrower;     // section "explosives"
    std::optional<KnockedDown> knocked;     // section "explosives"
    std::optional<Melee> melee;             // section "melee" (F8)
    std::optional<Stamina> stamina;         // section "melee" 8 (souls-combat.md)
    std::optional<PoiseMeter> poiseMeter;   // section "melee" 8
    std::optional<Social> social;           // section "social" (C20)
    std::optional<SocialFight> socialFight; // section "social" (C20)
    std::optional<Lovin> lovin;             // section "social" 2 (docs/design/lovin.md)
    std::optional<KissDate> kissDate;       // section "social" 4
    std::optional<ConcubineAsk> concubineAsk;  // section "social" 5 (docs/design/concubines.md)
    std::optional<bool> forcedWear;         // section "forcedWear": worn on the player's "Wear" order
    std::optional<SaveTalking> talking;     // section "social" 3 (AN1)
    std::optional<Staggered> staggered;     // section "combat" 3 (AN1)
    std::optional<Poise> poise;             // section "combat" 4 (body-health.md part C)
    std::optional<BlastPunted> punted;      // section "punted"
    std::optional<SaveApparel> apparel;     // section "apparel" (format 20 on)
    std::optional<RecoilKick> kick;         // section "feel"
    std::optional<DodgeRoll> roll;          // section "feel"
    std::optional<SaveMotion> motion;       // section "motion"
    std::optional<Traverse> traverse;       // section "parkour" (docs/design/parkour.md)
    std::optional<JumpPackFuel> jumpPackFuel;  // section "jumpPacks" (aircraft.md)
    std::optional<Facility> facility;       // section "facilities" (facilities.md)
    std::optional<InsideFacility> insideFacility;  // section "facilities"
    std::optional<Grave> grave;             // section "burials" (burials.md)
    std::optional<BodyMark> bodyMark;       // section "burials"
    std::optional<DeathRecord> deathRecord;  // section "burials"
    std::optional<LyingDead> lyingDead;     // section "facilities"
    std::optional<ColonyMech> colonyMech;   // section "facilities"
    std::optional<Binder> binder;           // section "binders" (binders.md)
    std::optional<MachineMind> machineMind;  // section "binders"
    std::optional<ExtraGenes> extraGenes;   // section "facilities"
    std::optional<Rider> rider;             // section "riding" (riding.md)
    std::optional<Mount> mount;             // section "riding"
    std::optional<MountUp> mountUp;         // section "riding"
    std::optional<OwnRide> ownRide;         // section "riding"
    std::optional<GotOff> gotOff;           // section "riding"
    std::optional<Saddled> saddled;         // section "riding"
    std::optional<OwnMount> ownMount;       // section "mountCalls" (mount-calls.md)
    std::optional<Thrown> thrown;           // section "thrown" (thrown-bodies.md)
    std::optional<Held> held;               // section "thrown"
    std::optional<Grab> grab;               // section "thrown"
    std::optional<EggClock> eggClock;       // section "eggLaying" (egg-laying.md)
    std::optional<Flight> flight;           // section "flight" (flight.md)
    std::optional<RiftClimber> climber;    // section "rifts" (void-rift.md)
    std::optional<Lurker> lurker;           // section "lurkers" (haunts.md)
    std::optional<WallRunner> wallRunner;   // section "wallRun" (wall-running.md)
    std::optional<Gazer> gazer;             // section "gaze" (onlooker.md)
    std::optional<Gliding> gliding;         // section "gliders" (gliders.md)
    std::optional<Levitating> levitating;   // section "levitation" (Levitate.h)
    std::optional<Terrified> terrified;     // section "dread" (Dread.h)
    std::optional<CraftFare> fare;          // section "workFlights"
    std::optional<Stranded> stranded;       // section "workFlights"
    std::optional<Wings> wings;             // section "wings"
    std::optional<RunDown> runDown;         // section "thrown"
    std::optional<Checked> checked;         // section "thrown"
    std::optional<Perch> perch;             // section "parkour"
    std::optional<Hang> hang;               // section "parkour" (version 2)
    std::optional<RunMemory> runMemory;     // section "parkour" (version 2)
    std::optional<Hop> hop;                 // section "parkour" (version 3)
    std::optional<InCover> inCover;         // section "cover"
    std::optional<HandCarry> handCarry;     // section "pawnCarry" (pawn-carry.md)
    std::optional<HandCarried> handCarried; // section "pawnCarry"
    std::optional<Executioner> executioner;  // section "executions" (executions.md)
    std::optional<ExecutionVictim> executionVictim;
    std::optional<Grudges> grudges;
    std::optional<BodyLies> bodyLies;
    std::optional<PartyMember> party;       // section "party" (party.md)
    std::optional<GearChoice> gearChoice;   // section "gearChoice" (gear-choice.md)
    std::optional<ApparelOwner> apparelOwner;  // section "gearChoice"
    std::optional<MedicalSettings> medical;  // section "medicine"
    std::optional<SaveOperations> operations;  // section "medicine" (H3, version 2 on)
    std::optional<std::vector<Entity>> stowed;  // section "weapons" (P1): Gear::stowed
    std::optional<WeaponSwitch> weaponSwitch;   // section "weapons"
    std::optional<HandsFree> handsFree;         // section "spells"
    std::optional<GettingClear> gettingClear;   // section "spells"
    std::optional<Entity> offhand;              // section "weapons" 2 (dual wielding): Gear::offhand
    std::optional<std::vector<Entity>> inventory;  // section "inventory": Gear::inventory (docs/design/inventory.md)
    std::optional<Turret> turret;           // section "defense" (F11)
    std::optional<Artillery> artillery;     // section "artillery" (mortars, rocketswarm launchers)
    std::optional<SaveShell> shell;
    std::optional<Trap> trap;               // section "defense" (F11)
    std::optional<SaveAttunement> attunement;   // section "resonance" (X2)
    std::optional<SaveCasting> casting;         // section "resonance"
    std::optional<Stunned> stunned;             // section "resonance"
    std::optional<Patching> patching;           // section "patch" (body-health.md part B)
    std::optional<ResonanceEffects> resonanceFx;  // section "resonance"
    std::optional<Prisoner> prisoner;       // section "prisoners" (C22)
    std::optional<PrisonBed> prisonBed;     // section "prisoners" (C22)
    std::optional<ArrestOrder> arrest;      // section "prisoners" version 3
    std::optional<Slave> slave;             // section "prisoners" version 4 (slaves)
    std::optional<OilPart> oilPart;         // "oil" section
    std::optional<SaveTrapCatch> trapCatch;  // "waters" section
    std::optional<PoolPart> poolPart;       // section "pools"
    std::optional<Swim> swim;               // section "pools"
    std::optional<SwimFresh> swimFresh;     // section "pools"
    std::optional<Fuel> fuel;               // "fuel" section (C11)
    std::optional<StoreIn> storeIn;         // "crafting" section (C14)
    std::optional<SaveRepair> repair;       // "repair" section (P4)
    std::optional<MentalBreaker> mentalBreaker;  // section "mentalBreaks" (C19)
    std::optional<Visitor> visitor;         // section "trade" (C23)
    std::optional<Inspired> inspired;            // section "inspirations" (C25)
    std::optional<AwayPawn> away;                // section "maps" (W5)
    std::optional<ConcubineRole> concubineRole;  // section "attendants" (docs/design/concubines.md)
    std::optional<RoleAnswer> roleAnswer;
    std::optional<Attended> attended;
    std::optional<Outing> outing;                // section "outings" (outland.md): walking out past the edge or home
    std::optional<Window> window;                // section "windows" (docs/design/windows.md)
    std::optional<MovePlan> movePlan;            // section "workHere": M ordered this building moved
    std::optional<SaveMark> noRepair;            // section "workHere": R switched repair off for this building
    std::optional<SaveMark> forbidden;           // section "marks": the player forbade this item or corpse
    std::optional<SaveMark> haulMarked;          // section "marks": a chunk marked to be hauled
    std::optional<Toppled> toppled;              // section "topple" (solids.md): knocked over, and how it lies
    std::optional<SaveMark> uprightMarked;       // section "topple": the Upright order
    std::optional<SaveMark> toppledWasOn;        // section "topple": switched on when it fell
    std::optional<BuildingHoles> holes;          // section "holes" (wall-holes.md): where it was struck, for its holes
    std::optional<SaveForcedWork> forcedWork;    // section "workHere" (docs/design/jobs.md "Work here")
    std::optional<SaveMark> unowned;             // section "owners": not the colony's building
    std::optional<SiteStock> siteStock;          // section "sites": loot of a place to explore, not taken yet
    std::optional<SaveMark> sitePost;            // section "sites": one of its guards
    std::optional<Rigged> rigged;                // section "sites": its traps and turrets
    std::optional<ClusterPart> clusterPart;      // section "clusters": of a Remnant cluster
    std::optional<HouseGuest> houseGuest;        // section "travellers"
    std::optional<QuestPrey> questPrey;
    std::optional<StoryPerson> storyPerson;
    std::optional<StoryChief> storyChief;        // the same: a chief the story is about
    std::optional<QuestGuest> questGuest;        // section "sites": somebody a quest is about
    std::optional<SaveMark> coreTaken;           // section "cores": a dead machine whose core was taken (CoreTaken)
    std::optional<MagnetHold> magnetHold;        // section "magnet": what its gauntlets hold (magnet-gauntlets.md)
    std::optional<MagnetFlung> magnetFlung;      // section "magnet": a flung thing in the air (it comes down on load)
    std::optional<SaveMark> magnetAdapted;       // section "magnet": a machine the gauntlets can't stun again
    std::optional<InPod> inPod;                  // section "magnet": a colonist still in its landing pod (crash-landing.md)
    std::optional<SaveMark> podOpen;             // section "magnet": a landing pod whose hatch has blown
    std::optional<EnergyShield> energyShield;    // section "mechWarfare": a machine's dome (mech-warfare.md)
    std::optional<BeltCharge> beltCharge;        // section "shieldBelts": a shield belt's charge (shield-belts.md)
    std::optional<Biocode> biocode;              // section "biocode": the one pawn a locked weapon answers to
    std::optional<WorkRecord> workRecord;        // section "jobTitles": what work a person has done (job-titles.md)
    std::optional<MechMove> mechMove;    // section "mechMoves": a war machine's own moves (mech-moves.md)
    std::optional<MechWreck> mechWreck;  // section "mechMoves": when a dead machine fell
    std::optional<MechAbilityWait> mechAbilities;  // section "mechWarfare": a disruptor's pulse and hack waits
};

// Another map (W5): its tile, when it was made and its whole sim as a save of its own.
struct SaveOtherMap {
    int tile = -1;
    int64_t madeAt = 0;
    std::vector<uint8_t> save;
};

// A stockpile zone, with its filter by defName.
struct SaveZone {
    uint32_t id = 0;
    StoragePriority priority = StoragePriority::Normal;
    std::vector<std::string> disallowed;  // Things defNames
    std::vector<CellPos> cells;
};

// The plant layer as parallel lists, one entry per plant in cell order (format 9 on).
struct SavePlants {
    std::vector<std::string> defs;  // defNames of the plants' Things defs, in the order first met
    std::vector<uint32_t> cells;    // cell index in the map
    std::vector<uint32_t> defIndex;  // into `defs`
    std::vector<uint32_t> growth;
    std::vector<uint32_t> ageHours;
    std::vector<uint32_t> damage;  // section v2 on: hit points lost (docs/design/structure-damage.md)
    // v3 on, a joined tile: only the cells that differ from the seed's plants grown on (Plants::changes).
    bool onlyChanges = false;
    uint64_t origin = 0;
    std::vector<uint32_t> hours;
    std::vector<uint32_t> growing;
    std::vector<uint32_t> bare;
};

// The rock layer as parallel lists, one entry per rock or ore cell in cell order (format 10 on).
// Rock cells missing from it were mined.
struct SaveMineables {
    bool cavesKept = false;         // section "caves": with the lair's walls and what stands in caves, and their scars
    std::map<int, uint8_t> scars;
    std::vector<std::string> defs;  // defNames of the rock and ore Things defs, in the order first met
    std::vector<uint32_t> cells;    // cell index in the map
    std::vector<uint32_t> defIndex;  // into `defs`
    std::vector<uint32_t> hitPoints;
    // Section "mining" v2, a joined tile: only the cells that aren't as the seed made them, and those dug out.
    bool onlyChanges = false;
    std::vector<uint32_t> dug;
};

// Deep resources (section "deep", docs/design/deep-mining.md): the item defNames, then one entry per cell in cell order,
// then the work scanners and drills have done.
struct SaveDeep {
    std::vector<std::string> defs;
    std::vector<uint32_t> cells;
    std::vector<uint32_t> defIndex;
    std::vector<uint32_t> units;
    std::vector<CellPos> workAt;
    std::vector<double> work;
    std::vector<std::string> tune;  // v2: a long-range scanner's ore per machine, "" for none
    uint64_t rngState = 0;
    uint64_t rngIncrement = 1;
    uint64_t found = 0;
    uint64_t portions = 0;
};

// The player's marks on rock and plants (format 10 on), in cell order.
struct SaveDesignations {
    std::vector<uint32_t> cells;
    std::vector<uint8_t> kinds;
};

// A floor laid on a cell (section "roomstats").
struct SaveFloor {
    uint32_t cell = 0;
    std::string def;  // Terrain defName
    std::string stuff;  // what it is made of (section version 3), empty for none
};

// The weather: which kinds it is, when it ends, its random stream, and the snow as parallel lists, one
// entry per cell with snow in cell order (section "weather").
struct SaveWeather {
    std::string current;   // Weathers defNames, empty for none
    std::string previous;
    int64_t startedAt = 0;
    int64_t endsAt = 0;
    uint64_t rngState = 0;
    uint64_t rngIncrement = 0;
    std::vector<uint32_t> snowCells;  // cell index in the map
    std::vector<uint32_t> snowDepth;  // hundredths of a percent
};

struct SavePending {
    uint64_t id = 0;
    Command command;
};

struct SaveData {
    std::string simVersion;
    uint64_t defsHash = 0;
    SimSettings settings;
    int64_t seconds = 0;
    // Section "clock" (docs/design/day-length.md). A save from before it has none: the step clock
    // was the calendar's (-1 here) and the day 48 minutes.
    int64_t steps = -1;
    int dayMinutes = kBaseDayMinutes;
    int calendarAcc = 0;
    uint64_t rngState = 0;
    uint64_t rngIncrement = 0;
    uint64_t groundHash = 0;
    std::optional<CellPos> stockpile;
    std::vector<uint32_t> haulers;
    uint64_t hauls = 0;
    uint64_t failedJobs = 0;
    uint64_t repaths = 0;  // format 3 on
    std::vector<std::string> setupErrors;
    uint64_t submitted = 0;
    std::vector<SavePending> pending;
    std::vector<LoggedCommand> commandLog;
    std::vector<Checkpoint> checkpoints;
    // Entity ids no thing uses at the moment, in the order the registry reuses them (the next
    // one first), so a loaded sim hands out the same ids as the one that was saved.
    std::vector<uint32_t> freeIds;
    std::vector<SaveEntity> entities;  // live things, in id order
    PathSavedState paths;              // the path queue (format 2 on)
    DangerSavedState danger;           // section "danger"
    uint32_t nextZoneId = 1;           // format 4 on
    std::vector<SaveZone> zones;
    SavePlants plants;                 // format 10 on
    bool hasRock = false;              // the file has the rock layer (format 12 on); older saves keep the generated one
    SaveMineables mineables;           // format 12 on
    std::vector<SaveDrugPawn> drugPawns;  // section "drugs"

    SaveDesignations designations;     // format 12 on
    ResearchState research;            // section "research"
    ShipState ship;                    // section "ship"
    StarshipState starship;            // section "starship"
    std::vector<Caravan> caravans;     // section "caravans" (W4)
    int caravanNextId = 1;
    std::vector<PodGroup> podGroups;   // section "pods"
    std::vector<PodFlight> podFlights;
    int podNextGroup = 1;
    int podNextFlight = 1;
    std::vector<GlideTune> glideTunes;  // section "gliders"
    float moodWealth = 0.0f;           // section "expectations": the wealth the mood system measured, and when
    int64_t moodWealthAt = -1;
    TravelState travel;                // section "travel" (P5)
    // Section "talents" (P3): per protagonist, parallel lists in pawn order.
    std::vector<Entity> talentPawns;
    std::vector<int64_t> talentXp;
    std::vector<std::vector<std::string>> talentNames;
    std::vector<std::vector<int32_t>> talentRanks;
    struct TalentMoment {  // section 2: moves in use, the barrier and the moments talents count at
        std::vector<std::string> moves;
        std::vector<int32_t> active;
        std::vector<int32_t> cooldown;
        std::vector<int32_t> cooldownFrom;
        std::vector<float> spent;  // section 4: what is gone of a toggle's charge
        float barrier = 0.0f;
        int32_t killLeft = 0;
        int32_t stillFor = 0;
        float lastX = 0.0f;
        float lastY = 0.0f;
        bool hurt = false;
        int32_t bonus = 0;  // section 3: points given by the story
    };
    std::vector<TalentMoment> talentMoments;
    // Section "roomstats" (C17): floors, filth, what pawns carry on their shoes, beauty needs.
    bool hasRoomStats = false;
    std::vector<uint32_t> driedCells;  // section "terrain": water cells a moisture pump dried, in order
    Map::LevelState levelled;          // section "terrain" 2: ground levelled for structures (docs/design/levelling.md)
    Map::EarthState earth;             // section "terrain" 3: corners waiting for earthworks (docs/design/earthworks.md)
    std::vector<SaveFloor> floors;
    FilthState filth;
    RoomStatsState roomStats;
    int wildAnimals = 0;               // section "animals": SimSettings::wildAnimals
    AnimalSaved animals;               // section "animals": the system's own state
    RaidState raids;                   // section "raids" (F6)
    CommanderState commander;          // section "commander" (docs/design/commander.md)
    bool volcanoHere = false;         // section "volcano": SimSettings::volcano
    bool insectLair = false;          // section "lair" (docs/design/insect-lair.md); older saves have none
    CellPos lairAt{-1, -1, 0};
    LairState lair;
    std::string skyTown;               // section "skyTown": the town scene whose mountain island is part of this map (docs/design/sky-towns.md)
    MoundState mounds;                   // section "mounds" (docs/design/monsters.md)
    PartyState party;                  // section "party": the player's party (docs/design/party.md)
    SquadLayerState squads;            // section "squads": the RTS command layer (docs/design/squads.md)
    QuestSystemState quests;           // section "quests" (Q1)
    HusbandrySaved husbandry;          // section "husbandry": animal zones and counters
    BreedingStats breeding;            // section "breeding": the counters (N4)
    FireSaved fire;                    // section "fire": fires, burnt ground, the home area (E4)
    GasSaved gas;                      // section "gas": smoke and tox gas by cell (docs/design/gas.md)
    OilSaved oil;                      // section "oil": tar patches, drums about to burst (docs/design/oil.md)
    bool oilSaved = false;
    FishingSaved fishing;              // section "waters" (docs/design/fishing.md, boats.md)
    std::vector<BoatSaved> boats;
    std::vector<CellPos> geyserCells;  // section "vents": where steam vents, also with nothing standing there for a moment
    bool ventsSaved = false;           // the save has that section
    FloodSaved flood;                  // section "flood": moving water by cell (docs/design/flood.md)
    std::vector<RoomTemperature> roomTemperatures;  // section "temperature" (E2)
    std::vector<Thermostat> thermostats;            // section "thermostats"
    std::vector<CellPos> upperFloors;  // section "levels" (M1), by level then row
    struct SavedFloorStyle {
        CellPos cell;
        std::string def;
    };
    std::vector<SavedFloorStyle> floorStyles;  // section "levels" 2: the looks of upper floors (the vehicle workshop)
    struct SavedDeferredPlan {
        std::string def;
        std::string stuff;
        CellPos cell;
        int rot = 0;
    };
    std::vector<SavedDeferredPlan> deferredPlans;  // section "levels" 2: plans upstairs waiting for their floor
    RoofCollapseSaved roofs;           // section "roofs" (M3)
    std::vector<std::pair<uint64_t, RoofMark>> roofMarks;  // section "roofs" 2: the roof areas
    std::vector<PitchedRoofSaved> pitchedRoofs;           // section "roofs" 3: slanted roofs (sneed 2026-12-07)
    std::vector<std::pair<int, uint8_t>> glassStyles;     // section "roofs" 4: glass house roof shapes (glass-houses.md)
    AreasSaved areas;                  // section "areas": allowed areas and who is limited to one
    DepartmentsSaved departments;      // section "departments": departments, who is in them (docs/design/departments.md)
    struct SavedStockOrder {
        StockOrder order;  // `item` and `about` by name below
        std::string item;
        std::string about;
        std::vector<Entity> benches;
        std::vector<uint32_t> bills;
    };
    std::vector<SavedStockOrder> stockOrders;  // section "departments"
    uint32_t nextStockOrder = 1;
    BaseWearState baseWear;            // section "baseWear": how the base has aged (docs/design/base-wear.md)
    GrimeState grime;                  // section "grime": dirt and blood on bodies (docs/design/grime.md)
    AirdropSaved airdrops;             // section "airdrops": paratroopers' craft (docs/design/gliders.md)
    LandingSaved landing;              // section "landing": the landing zone and shuttles (docs/design/landing.md)
    MechOrder mechOrder = MechOrder::Guard;  // section "facilities": what the colony's machines were told
    MountCallState mountCalls;         // section "mountCalls" (docs/design/mount-calls.md)
    RidingSaved riding;                // section "riding" (docs/design/riding.md)
    std::vector<Nest> nests;      // section "nests" (docs/design/harpies.md)
    WorkFlightsSaved workFlights;  // section "workFlights" (docs/design/sky-rocks.md)
    std::vector<SkyTreeRecord> topTrees;             // section "skyTops" (docs/design/sky-rocks.md)
    std::vector<std::array<int, 2>> topCorners, topCells;
    AircraftSaved aircraft;            // section "aircraft": the gunship and the riding drone (docs/design/aircraft.md)
    DevOptions dev;                    // in the same section
    DevEventState devEvents;           // section "devEvents": what the developer menu made (docs/design/dev-events.md)
    std::vector<std::pair<Entity, uint32_t>> devSpawned;
    GodModeState godMode;              // section "godMode": god mode for testing (docs/design/god-mode.md)
    std::vector<std::pair<Entity, double>> powerWatts;  // section "powerWatts": what each generator gives and consumer draws now
    Wires::Saved wires;                // section "wires": hanging power wires (docs/design/power-wires.md)
    AbilitySystem::Saved abilities;   // section "abilities" (docs/design/abilities.md)
    SpellSystem::Saved spells;        // section "spells"
    DreadSystem::Saved dread;         // section "dread"
    RiftSystem::Saved rifts;          // section "rifts"
    FrostSystem::Saved frost;         // section "frost"
    VolcanoSystem::Saved volcano;     // section "volcano" (docs/design/volcano.md)
    CycloneSystem::Saved cyclones;    // section "cyclones" (docs/design/cyclone.md)
    std::vector<Things::Struck> struck;  // section "hitstop"
    int64_t held = 0;                 // section "timestop" (docs/design/abilities.md "Time stop")
    TimeStopState timeStop;
    bool stopped = false;
    Entity freed = kNoEntity;
    std::vector<Entity> loosed;
    RootSystem::Saved roots;          // section "roots"
    PortalSystem::Saved portals;     // section "portals" (docs/design/abilities.md "Dimensional door")
    GravitySystem::Saved gravity;     // section "singularities" (docs/design/abilities.md)
    SurgeSystem::Saved surge;         // section "surges" (docs/design/abilities.md)
    BlizzardSystem::Saved blizzards;  // section "blizzards" (the same)
    FrostNovaSystem::Saved nova;      // section "frostnova" (the same)
    WaveSystem::Saved waves;          // section "waves" (the same)
    MeteorSystem::Saved meteors;      // section "meteors" (the same)
    // Section "martial" (docs/design/martial-arts.md): focus and charges, moves under way, and what the master menu changed.
    struct Focus {
        Entity pawn = kNoEntity;
        float focus = 0.0f;
        std::vector<std::pair<std::string, int>> used;
    };
    std::vector<Focus> focus;
    std::vector<MartialMove> martial;
    std::vector<AbilityTune> abilityTuning;
    bool martialSaved = false;  // the file has that section: its two switches count
    bool spareFriends = true;
    bool spareBuilt = false;
    std::vector<FlungBody> flung;      // the same section
    Roads::Saved roads;                // section "roads": built roads and their damage (docs/design/roads.md)
    SeveredSaved severed;              // section "severed": cut-off limbs and heads lying about (body-health.md part F)
    SaveDeep deep;                     // section "deep"
    std::vector<OutfitPolicy> outfits;  // section "apparel"; empty: the outfits the defs make
    uint32_t nextOutfitId = 1;
    SpoilageState spoilageState;                    // section "spoilage" (C16)
    CraftingState craftingState;                    // section "crafting" (C14)
    FarmingSaved farming;                           // section "farming" (C13)
    bool hasWeather = false;           // the file has the weather section; older saves start it fresh
    SaveWeather weather;
    TradeState trade;                  // section "trade" (C23)
    std::string towns;                 // section "towns": the town brain's save text, only with towns (town-ai.md)
    ArenaState arena;                  // section "arena"
    CityLifeState cityLife;            // section "cityLife"
    std::vector<district::BreakMark> cityDamage;  // section "cityDamage"
    CustomsState customs;              // section "customs" (docs/design/customs.md)
    CallerState caller;                // section "caller" (docs/design/party-line.md)
    bool hasNarrator = false;          // section "narrator" (T1); older saves keep the narrator off
    NarratorState narrator;
    bool hasDisasters = false;         // section "disasters" (T3); older saves have none on
    DisasterState disasters;
    WorldSettings world;               // section "world" (W2): SimSettings::world; older saves have no world
    uint64_t worldHash = 0;            // the world's hash when saved, checked against the one made again
    bool hasNature = false;            // section "nature" (T2)
    NatureState nature;
    std::vector<SaveOtherMap> maps;    // section "maps" (W5)
    std::vector<SleepingMap> asleep;
    uint64_t freshPrint = 0;
    std::vector<JoinedChase> chases;
    std::vector<ShuttleTrip> shuttleTrips;  // section "shuttleTrips" (outland.md step 3)
    std::vector<std::pair<std::string, std::string>> fallDefs;  // of clusters.falls: the def and stuff names
    ClusterState clusters;             // section "clusters": Remnant clusters (docs/design/mech-clusters.md)
    SiteState sites;                   // section "sites": places to explore (docs/design/explore-sites.md)
    AssaultState assault;              // section "assault" (assault.md)
    AllyState allies;                  // section "allies" (allies.md)
    std::vector<int> razedTiles;
    FastTravelState fastTravel;        // section "fastTravel" (fast-travel.md)
    std::optional<TrainSystem::Saved> trains;  // section "trains": the trains on the map (railway.md)
    std::vector<std::pair<int, float>> decks;  // section "decks": bridge cells and the height each deck lies at (roads-bridges.md)
    EconomyState economy;              // section "economy" (economy.md)
    GatheringState gatherings;         // section "gatherings" (gatherings.md)
    WildSaved wildlife;                // section "wildlife" (wildlife.md)
    ConvoyState convoys;               // section "convoys" (convoys.md)
    RoadState traffic;                 // section "roadTraffic" (road-traffic.md)
    std::vector<std::pair<Entity, TrainFolk>> trainFolk;  // section "trainFolk" (railway.md)
    std::vector<std::pair<uint32_t, int64_t>> trainPeopled;
    std::vector<std::pair<uint32_t, int>> trainStood;
    NewcomerState newcomers;           // section "newcomers" (newcomers.md)
};

// ---- Archives ------------------------------------------------------------------------------
//
// Each archive offers: value (numbers, bools, enums), text, note (JSON only), group, list,
// optional, section, require (checks while reading), kReading, version() (the file's format) and
// sectionVersion() (the version of the section being read or written; 1 in formats 6 to 19).

class SaveBinaryWriter {
public:
    static constexpr bool kReading = false;
    uint32_t version() const { return kSaveFormatVersion; }
    uint32_t sectionVersion() const { return sectionVersion_; }

    template <typename T>
    void value(const char*, T& v) {
        put(v);
    }
    void text(const char*, std::string& s) {
        put(static_cast<uint32_t>(s.size()));
        bytes_.insert(bytes_.end(), s.begin(), s.end());
    }
    void note(const char*, const char*) {}
    template <typename F>
    void group(const char*, F fn) {
        fn();
    }
    template <typename T, typename F>
    void list(const char*, std::vector<T>& items, F fn) {
        put(static_cast<uint32_t>(items.size()));
        for (T& item : items) {
            fn(item);
        }
    }
    template <typename T, typename F>
    void optional(const char*, std::optional<T>& item, F fn) {
        put(item.has_value());
        if (item) {
            fn(*item);
        }
    }
    void require(bool, const char*) {}
    // A section: its name, its version, its size in bytes, then what `fn` writes.
    template <typename F>
    void section(const char* name, uint32_t current, F fn) {
        std::string title = name;
        text(nullptr, title);
        put(current);
        const size_t sizeAt = bytes_.size();
        put(uint32_t{0});
        const uint32_t outer = sectionVersion_;
        sectionVersion_ = current;
        fn();
        sectionVersion_ = outer;
        const uint32_t size = static_cast<uint32_t>(bytes_.size() - sizeAt - sizeof(uint32_t));
        for (size_t k = 0; k < sizeof(uint32_t); ++k) {
            bytes_[sizeAt + k] = static_cast<uint8_t>((size >> (8 * k)) & 0xFF);
        }
    }

    std::vector<uint8_t>& bytes() { return bytes_; }

private:
    template <typename T>
    void put(T v) {
        if constexpr (std::is_enum_v<T>) {
            put(static_cast<std::underlying_type_t<T>>(v));
        } else if constexpr (std::is_same_v<T, bool>) {
            bytes_.push_back(v ? 1 : 0);
        } else if constexpr (std::is_floating_point_v<T>) {
            using Bits = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
            Bits bits = 0;
            std::memcpy(&bits, &v, sizeof bits);
            put(bits);
        } else {
            static_assert(std::is_integral_v<T>, "save numbers, bools and enums");
            const auto bits = static_cast<std::make_unsigned_t<T>>(v);
            for (size_t k = 0; k < sizeof(T); ++k) {
                bytes_.push_back(static_cast<uint8_t>((static_cast<uint64_t>(bits) >> (8 * k)) & 0xFF));
            }
        }
    }

    std::vector<uint8_t> bytes_;
    uint32_t sectionVersion_ = 0;
};

class SaveBinaryReader {
public:
    static constexpr bool kReading = true;

    SaveBinaryReader(const uint8_t* data, size_t size, uint32_t version) : data_(data), size_(size), version_(version) {}

    uint32_t version() const { return version_; }
    uint32_t sectionVersion() const { return version_ >= kSaveSectionsFormat ? sectionVersion_ : kSaveLegacySectionVersion; }
    bool failed() const { return !error_.empty(); }
    const std::string& error() const { return error_; }
    bool atEnd() const { return pos_ == size_; }
    void fail(const std::string& message) {
        if (error_.empty()) {
            error_ = message;
        }
    }

    // Format 20 on: reads the list of sections (name, version, size, bytes) up to the end, so
    // section() can find each by name whatever order the file has them in.
    void readSections() {
        while (!failed() && !atEnd()) {
            SaveSectionSpan span;
            text(nullptr, span.name);
            get(span.version);
            uint32_t size = 0;
            get(size);
            if (failed() || size > size_ - pos_) {
                fail("the save file is cut short");
                return;
            }
            for (const SaveSectionSpan& other : sections_) {
                if (other.name == span.name) {
                    fail("the save file is damaged (it has two '" + span.name + "' sections)");
                    return;
                }
            }
            span.offset = pos_;
            span.size = size;
            pos_ += size;
            sections_.push_back(std::move(span));
        }
    }
    // Reads one section with `fn`. A section the file doesn't have is skipped and keeps its
    // defaults: the file is from before that section existed.
    template <typename F>
    void section(const char* name, uint32_t newest, F fn) {
        if (failed()) {
            return;
        }
        SaveSectionSpan* span = nullptr;
        for (SaveSectionSpan& s : sections_) {
            if (s.name == name) {
                span = &s;
            }
        }
        if (span == nullptr) {
            return;
        }
        span->read = true;
        if (span->version == 0 || span->version > newest) {
            fail("this save's '" + span->name + "' section is version " + std::to_string(span->version) +
                 ", made by a newer version of the game (this one reads up to " + std::to_string(newest) + ")");
            return;
        }
        const uint8_t* const outerData = data_;
        const size_t outerSize = size_;
        const size_t outerPos = pos_;
        data_ = outerData + span->offset;
        size_ = span->size;
        pos_ = 0;
        sectionVersion_ = span->version;
        fn();
        if (!failed() && !atEnd()) {
            fail("the save file is damaged (its '" + span->name + "' section has extra data)");
        }
        data_ = outerData;
        size_ = outerSize;
        pos_ = outerPos;
        sectionVersion_ = 0;
    }
    // A section no section() call asked for: the file was made by a newer version of the game.
    const std::string* unknownSection() const {
        for (const SaveSectionSpan& s : sections_) {
            if (!s.read) {
                return &s.name;
            }
        }
        return nullptr;
    }

    template <typename T>
    void value(const char*, T& v) {
        get(v);
        if constexpr (std::is_same_v<T, Entity>) {
            if (remap_ != nullptr) {
                v = (*remap_)(v);
            }
        }
    }
    // Every thing id read goes through `remap` (W5: things moved to another sim get its ids).
    void setRemap(const std::function<Entity(Entity)>* remap) { remap_ = remap; }
    void text(const char*, std::string& s) {
        uint32_t length = 0;
        get(length);
        if (failed() || length > size_ - pos_) {
            fail("the save file is cut short");
            s.clear();
            return;
        }
        s.assign(reinterpret_cast<const char*>(data_ + pos_), length);
        pos_ += length;
    }
    void note(const char*, const char*) {}
    template <typename F>
    void group(const char*, F fn) {
        fn();
    }
    template <typename T, typename F>
    void list(const char*, std::vector<T>& items, F fn) {
        uint32_t count = 0;
        get(count);
        // Every element takes at least a byte, so a bigger count is a damaged file; checking
        // keeps a bad count from asking for gigabytes.
        if (failed() || count > size_ - pos_) {
            fail("the save file is cut short");
            items.clear();
            return;
        }
        items.clear();
        items.resize(count);
        for (T& item : items) {
            fn(item);
            if (failed()) {
                return;
            }
        }
    }
    template <typename T, typename F>
    void optional(const char*, std::optional<T>& item, F fn) {
        bool present = false;
        get(present);
        item.reset();
        if (present && !failed()) {
            item.emplace();
            fn(*item);
        }
    }
    void require(bool ok, const char* message) {
        if (!ok) {
            fail(message);
        }
    }

private:
    template <typename T>
    void get(T& v) {
        if constexpr (std::is_enum_v<T>) {
            std::underlying_type_t<T> raw{};
            get(raw);
            v = static_cast<T>(raw);
        } else if constexpr (std::is_same_v<T, bool>) {
            uint8_t raw = 0;
            get(raw);
            if (raw > 1) {
                fail("the save file is damaged (a yes/no value is neither)");
            }
            v = raw == 1;
        } else if constexpr (std::is_floating_point_v<T>) {
            using Bits = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
            Bits bits = 0;
            get(bits);
            std::memcpy(&v, &bits, sizeof bits);
        } else {
            static_assert(std::is_integral_v<T>, "save numbers, bools and enums");
            if (sizeof(T) > size_ - pos_) {
                fail("the save file is cut short");
                pos_ = size_;
                v = T{};
                return;
            }
            uint64_t bits = 0;
            for (size_t k = 0; k < sizeof(T); ++k) {
                bits |= static_cast<uint64_t>(data_[pos_ + k]) << (8 * k);
            }
            pos_ += sizeof(T);
            v = static_cast<T>(static_cast<std::make_unsigned_t<T>>(bits));
        }
    }

    struct SaveSectionSpan {
        std::string name;
        uint32_t version = 0;
        size_t offset = 0;
        size_t size = 0;
        bool read = false;
    };

    const uint8_t* data_;
    size_t size_;
    size_t pos_ = 0;
    uint32_t version_;
    uint32_t sectionVersion_ = 0;
    std::vector<SaveSectionSpan> sections_;
    std::string error_;
    const std::function<Entity(Entity)>* remap_ = nullptr;
};

class SaveJsonWriter {
public:
    static constexpr bool kReading = false;

    explicit SaveJsonWriter(SaveJson& root) : cur_(&root) {}
    uint32_t version() const { return kSaveFormatVersion; }
    uint32_t sectionVersion() const { return sectionVersion_; }

    template <typename T>
    void value(const char* name, T& v) {
        if constexpr (std::is_enum_v<T>) {
            slot(name) = static_cast<std::underlying_type_t<T>>(v);
        } else {
            slot(name) = v;
        }
    }
    void text(const char* name, std::string& s) { slot(name) = s; }
    void note(const char* name, const char* s) { slot(name) = s; }
    template <typename F>
    void group(const char* name, F fn) {
        SaveJson* saved = cur_;
        cur_ = &slot(name);
        if (name != nullptr) {
            *cur_ = SaveJson::object();
        }
        fn();
        cur_ = saved;
    }
    template <typename T, typename F>
    void list(const char* name, std::vector<T>& items, F fn) {
        SaveJson& array = slot(name);
        array = SaveJson::array();
        SaveJson* saved = cur_;
        for (T& item : items) {
            array.push_back(nullptr);
            cur_ = &array.back();
            fn(item);
        }
        cur_ = saved;
    }
    template <typename T, typename F>
    void optional(const char* name, std::optional<T>& item, F fn) {
        if (item) {
            group(name, [&] { fn(*item); });
        }
    }
    void require(bool, const char*) {}
    template <typename F>
    void section(const char* name, uint32_t current, F fn) {
        group(name, [&] {
            slot("version") = current;
            sectionVersion_ = current;
            fn();
            sectionVersion_ = 0;
        });
    }

private:
    SaveJson& slot(const char* name) { return name != nullptr ? (*cur_)[name] : *cur_; }

    SaveJson* cur_;
    uint32_t sectionVersion_ = 0;
};

// ---- What the save holds, field by field ------------------------------------------------

template <typename Ar>
void saveCell(Ar& ar, CellPos& c) {
    ar.value("x", c.x);
    ar.value("y", c.y);
    ar.value("level", c.level);
}

template <typename Ar>
void saveTuning(Ar& ar, std::vector<QuestTune>& set) {
    ar.list("tuning", set, [&](QuestTune& t) {
        ar.text("key", t.key);
        ar.value("value", t.value);
    });
}

template <typename Ar>
void saveTuning(Ar& ar, std::vector<AbilityTune>& set) {
    ar.list("tuning", set, [&](AbilityTune& t) {
        ar.text("key", t.key);
        ar.value("value", t.value);
        ar.require(std::isfinite(t.value), "the save file has a bad setting of an ability");
    });
}

template <typename Ar>
void saveRect(Ar& ar, CellRect& r) {
    ar.value("minX", r.minX);
    ar.value("minY", r.minY);
    ar.value("sizeX", r.sizeX);
    ar.value("sizeY", r.sizeY);
    ar.value("level", r.level);
    ar.require(r.sizeX >= 0 && r.sizeY >= 0 && r.sizeX <= 4096 && r.sizeY <= 4096, "the save file has a bad area");
}

// Commands by name (format 20 on): the commands part of a save starts with the names of the
// command types it uses, and each command gives its type as a place in that list. Formats 6 to 19
// gave the type's place in the `Command` variant, which shifted whenever two tasks added commands
// at once; that table is kept below for them and never grows.
struct SaveCommandNames {
    std::vector<std::string> names;
    std::vector<Command> blanks;        // reading: a command of each named type, fields unset
    std::vector<uint16_t> indexOfType;  // writing: for each variant index, its place in `names`
};

template <typename>
inline constexpr bool kSaveNoSuchCommand = false;

// The area commands, one branch of the tail below.
template <typename Ar, typename Type>
void saveAreaCommand(Ar& ar, Type& c) {
    if constexpr (std::is_same_v<Type, CreateAreaCommand>) {
        ar.text("name", c.name);
    } else if constexpr (std::is_same_v<Type, PaintAreaCommand>) {
        ar.value("area", c.area);
        ar.group("rect", [&] { saveRect(ar, c.rect); });
        ar.value("add", c.add);
    } else if constexpr (std::is_same_v<Type, DeleteAreaCommand>) {
        ar.value("area", c.area);
    } else {
        static_assert(std::is_same_v<Type, AssignAreaCommand>, "save every area command here");
        ar.value("pawn", c.pawn);
        ar.value("area", c.area);
    }
}

// The jump pack and flying machine commands (docs/design/aircraft.md) and the orders about a slave, one branch of the tail below.
template <typename Ar, typename Type>
void saveFlightCommand(Ar& ar, Type& c) {
    if constexpr (std::is_same_v<Type, AbilityCommand>) {
        ar.value("action", c.action);
        ar.require(abilityActionOk(static_cast<int>(c.action)), "the save file has a bad ability command");
        ar.value("pawn", c.pawn);
        ar.text("key", c.key);
        ar.value("target", c.target);
        ar.value("x", c.x);
        ar.value("y", c.y);
        ar.value("z", c.z);
        ar.value("aimX", c.aimX);
        ar.value("aimY", c.aimY);
        ar.value("aimZ", c.aimZ);
        ar.value("open", c.open);
    } else if constexpr (std::is_same_v<Type, GliderCommand>) {
        ar.value("action", c.action);
        ar.require(static_cast<int>(c.action) <= static_cast<int>(GliderAction::Tune), "the save file has a bad glider command");
        ar.value("pawn", c.pawn);
        ar.value("x", c.x);
        ar.value("y", c.y);
        ar.value("value", c.value);
        ar.text("key", c.key);
    } else if constexpr (std::is_same_v<Type, SlaveCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("slave", c.slave);
    } else if constexpr (std::is_same_v<Type, JetJumpCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("x", c.x);
        ar.value("y", c.y);
    } else if constexpr (std::is_same_v<Type, AircraftCommand>) {
        ar.value("action", c.action);
        ar.require(static_cast<int>(c.action) <= static_cast<int>(AircraftAction::WorkUse), "the save file has a bad aircraft command");
        ar.text("def", c.def);
        ar.value("id", c.id);
        ar.value("pawn", c.pawn);
        ar.value("x", c.x);
        ar.value("y", c.y);
        ar.value("yaw", c.yaw);
        ar.value("faction", c.faction);
        if (ar.sectionVersion() >= 12) {  // trips to other tiles (outland.md step 3)
            ar.value("tile", c.tile);
            ar.value("map", c.map);
        }
    } else if constexpr (std::is_same_v<Type, RideCommand>) {
        ar.value("action", c.action);
        ar.require(static_cast<int>(c.action) <= static_cast<int>(RideAction::AutoTrips), "the save file has a bad riding command");
        ar.value("pawn", c.pawn);
        ar.value("mount", c.mount);
        ar.value("craft", c.craft);
        ar.value("seat", c.seat);
        ar.value("on", c.on);
    } else {
        static_assert(std::is_same_v<Type, PilotCommand>, "save every flight command here");
        ar.value("pawn", c.pawn);
        ar.value("fx", c.fx);
        ar.value("fy", c.fy);
        ar.value("up", c.up);
        ar.value("aimX", c.aimX);
        ar.value("aimY", c.aimY);
        ar.value("aimZ", c.aimZ);
        ar.value("hasAim", c.hasAim);
        ar.value("fire", c.fire);
        ar.value("boost", c.boost);
        if (ar.sectionVersion() >= 11) {  // right mouse steers the drone (sneed 2026-12-03)
            ar.value("steer", c.steer);
            ar.value("steerYaw", c.steerYaw);
            ar.value("steerPitch", c.steerPitch);
        }
    }
}

// Second half of the command chain, split out because MSVC stops at 127 nested else-if blocks (C1061).
template <typename Ar, typename Type>
void saveCommandTail(Ar& ar, Type& c) {
    if constexpr (std::is_same_v<Type, JetJumpCommand> || std::is_same_v<Type, AircraftCommand> || std::is_same_v<Type, PilotCommand> ||
                  std::is_same_v<Type, RideCommand> || std::is_same_v<Type, GliderCommand> || std::is_same_v<Type, SlaveCommand> || std::is_same_v<Type, AbilityCommand>) {
        saveFlightCommand(ar, c);
    } else if constexpr (std::is_same_v<Type, CreateAreaCommand> || std::is_same_v<Type, PaintAreaCommand> ||
                  std::is_same_v<Type, DeleteAreaCommand> || std::is_same_v<Type, AssignAreaCommand>) {
        saveAreaCommand(ar, c);
    } else if constexpr (std::is_same_v<Type, StartRaidCommand>) {
        ar.text("faction", c.faction);
        ar.value("points", c.points);
        ar.value("edge", c.edge);
    } else if constexpr (std::is_same_v<Type, SoundAlarmCommand>) {
        ar.value("on", c.on);
    } else if constexpr (std::is_same_v<Type, SetDefenseRoleCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("role", c.role);
        ar.value("hasSpot", c.hasSpot);
        ar.group("spot", [&] { saveCell(ar, c.spot); });
    } else if constexpr (std::is_same_v<Type, MarkShelterCommand>) {
        ar.group("cell", [&] { saveCell(ar, c.cell); });
        ar.value("clear", c.clear);
    } else if constexpr (std::is_same_v<Type, MarkAnimalCommand>) {
        ar.value("animal", c.animal);
        ar.text("mark", c.mark);
        ar.value("on", c.on);
    } else if constexpr (std::is_same_v<Type, MarkAnimalsInAreaCommand>) {
        ar.group("area", [&] { saveRect(ar, c.area); });
        ar.text("mark", c.mark);
        ar.value("on", c.on);
    } else if constexpr (std::is_same_v<Type, SetAnimalNameCommand>) {
        ar.value("animal", c.animal);
        ar.text("name", c.name);
    } else if constexpr (std::is_same_v<Type, SetTrainingCommand>) {
        ar.value("animal", c.animal);
        ar.text("trainable", c.trainable);
        ar.value("wanted", c.wanted);
    } else if constexpr (std::is_same_v<Type, CreateAnimalZoneCommand> || std::is_same_v<Type, RemoveAnimalZoneCellsCommand>) {
        ar.group("area", [&] { saveRect(ar, c.area); });
    } else if constexpr (std::is_same_v<Type, AssignAnimalZoneCommand>) {
        ar.value("animal", c.animal);
        ar.value("zone", c.zone);
    } else if constexpr (std::is_same_v<Type, SetBreedingCommand>) {
        ar.value("animal", c.animal);
        ar.value("zone", c.zone);
        ar.value("allow", c.allow);
    } else if constexpr (std::is_same_v<Type, MeleeCommand>) {
        auto* melee = &c;
        ar.value("pawn", melee->pawn);
        ar.value("target", melee->target);
        ar.value("mode", melee->mode);
        ar.require(melee->mode <= MeleeMode::Parry, "the save file has a bad melee mode");
        if (ar.sectionVersion() >= 9) {  // Elden Ring style presses (souls-combat.md)
            ar.value("heavy", melee->heavy);
            ar.value("running", melee->running);
            ar.value("jumping", melee->jumping);
            ar.value("hold", melee->hold);
        }
        if (ar.sectionVersion() >= 10) {  // the thrust (sneed 2026-11-29)
            ar.value("thrust", melee->thrust);
        }
        if (ar.sectionVersion() >= 16) {  // where the player clicked (sneed 2026-12-27)
            ar.value("aimX", melee->aimX);
            ar.value("aimY", melee->aimY);
        }
    } else if constexpr (std::is_same_v<Type, SetOutfitCommand>) {
        auto* setOutfit = &c;
        ar.value("pawn", setOutfit->pawn);
        ar.value("outfit", setOutfit->outfit);
    } else if constexpr (std::is_same_v<Type, EditOutfitCommand>) {
        auto* edit = &c;
        ar.value("outfit", edit->outfit);
        ar.list("disallowed", edit->disallowed, [&](std::string& name) { ar.text(nullptr, name); });
        ar.value("hitPointsMin", edit->hitPointsMin);
        ar.value("hitPointsMax", edit->hitPointsMax);
        ar.value("qualityMin", edit->qualityMin);
        ar.value("qualityMax", edit->qualityMax);
    } else if constexpr (std::is_same_v<Type, AddOutfitCommand>) {
        auto* addOutfit = &c;
        ar.text("name", addOutfit->name);
    } else if constexpr (std::is_same_v<Type, RemoveOutfitCommand>) {
        auto* removeOutfit = &c;
        ar.value("outfit", removeOutfit->outfit);
    } else if constexpr (std::is_same_v<Type, StripCommand>) {
        auto* strip = &c;
        ar.value("thing", strip->thing);
        ar.value("strip", strip->strip);
    } else if constexpr (std::is_same_v<Type, InteractCommand>) {
        ar.value("initiator", c.initiator);
        ar.value("recipient", c.recipient);
        ar.text("interaction", c.interaction);
        ar.value("outcome", c.outcome);
    } else if constexpr (std::is_same_v<Type, SuggestConcubineCommand>) {
        ar.value("asker", c.asker);
        ar.value("other", c.other);
        ar.value("end", c.end);
    } else if constexpr (std::is_same_v<Type, ConcubineRoleCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("on", c.on);
    } else if constexpr (std::is_same_v<Type, DodgeRollCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("dx", c.dx);
        ar.value("dy", c.dy);
    } else if constexpr (std::is_same_v<Type, SetMedicalCareCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("care", c.care);
    } else if constexpr (std::is_same_v<Type, ContractDiseaseCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("disease", c.disease);
        ar.value("severity", c.severity);
        ar.value("part", c.part);
    } else if constexpr (std::is_same_v<Type, SetWeatherCommand>) {
        auto* setWeather = &c;
        ar.text("weather", setWeather->weather);
        ar.value("hours", setWeather->hours);
    } else if constexpr (std::is_same_v<Type, SpendTalentPointCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("talent", c.talent);
    } else if constexpr (std::is_same_v<Type, UseTalentMoveCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("talent", c.talent);
    } else if constexpr (std::is_same_v<Type, AddTalentXpCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("amount", c.amount);
    } else if constexpr (std::is_same_v<Type, RearmTrapCommand>) {
        ar.value("trap", c.trap);
    } else if constexpr (std::is_same_v<Type, CarryWeaponCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("item", c.item);
    } else if constexpr (std::is_same_v<Type, SwitchWeaponCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("slot", c.slot);
        ar.require(static_cast<int>(c.slot) < kWeaponSlotCount, "the save file has a bad weapon slot");
    } else if constexpr (std::is_same_v<Type, CreateGrowingZoneCommand>) {
        ar.group("area", [&] { saveRect(ar, c.area); });
        ar.text("crop", c.crop);
    } else if constexpr (std::is_same_v<Type, RemoveGrowingZoneCellsCommand>) {
        ar.group("area", [&] { saveRect(ar, c.area); });
    } else if constexpr (std::is_same_v<Type, SetGrowingZoneCropCommand>) {
        ar.value("zone", c.zone);
        ar.text("crop", c.crop);
    } else if constexpr (std::is_same_v<Type, SetNarratorCommand>) {
        ar.text("narrator", c.narrator);
        ar.text("difficulty", c.difficulty);
    } else if constexpr (std::is_same_v<Type, FireIncidentCommand>) {
        ar.text("incident", c.incident);
        ar.value("points", c.points);
    } else if constexpr (std::is_same_v<Type, IgniteCommand>) {
        ar.group("cell", [&] { saveCell(ar, c.cell); });
        ar.value("size", c.size);
        ar.value("pawn", c.pawn);
        ar.value("force", c.force);
    } else if constexpr (std::is_same_v<Type, SetHomeAreaCommand>) {
        ar.group("area", [&] { saveRect(ar, c.area); });
        ar.value("add", c.add);
    } else if constexpr (std::is_same_v<Type, SetPrisonerModeCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("mode", c.mode);
    } else if constexpr (std::is_same_v<Type, SetPrisonBedCommand>) {
        ar.value("bed", c.bed);
        ar.value("on", c.on);
    } else if constexpr (std::is_same_v<Type, ArrestCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("on", c.on);
    } else if constexpr (std::is_same_v<Type, PlaceUpperFloorCommand>) {
        ar.group("area", [&] { saveRect(ar, c.area); });
        ar.value("remove", c.remove);
    } else if constexpr (std::is_same_v<Type, StartMentalBreakCommand>) {
        auto* start = &c;
        ar.value("pawn", start->pawn);
        ar.text("breakDef", start->breakDef);
    } else if constexpr (std::is_same_v<Type, EndMentalBreakCommand>) {
        auto* stop = &c;
        ar.value("pawn", stop->pawn);
    } else if constexpr (std::is_same_v<Type, StartStrategyRaidCommand>) {
        ar.text("faction", c.faction);
        ar.value("points", c.points);
        ar.value("edge", c.edge);
        ar.text("strategy", c.strategy);
        ar.value("hour", c.hour);
    } else if constexpr (std::is_same_v<Type, StarshipCommand>) {
        ar.text("action", c.action);
        ar.value("tile", c.tile);
        ar.value("pawn", c.pawn);
    } else if constexpr (std::is_same_v<Type, ShipCommand>) {
        ar.text("action", c.action);
        ar.value("thing", c.thing);
        ar.value("pawn", c.pawn);
    } else if constexpr (std::is_same_v<Type, TakeDrugCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("thing", c.thing);
    } else if constexpr (std::is_same_v<Type, SetDrugPolicyCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("policy", c.policy);
    } else if constexpr (std::is_same_v<Type, SetDrugPolicyEntryCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("drug", c.drug);
        ar.value("forAddiction", c.forAddiction);
        ar.value("forJoy", c.forJoy);
        ar.value("scheduled", c.scheduled);
        ar.value("daysFrequency", c.daysFrequency);
        ar.value("moodBelow", c.moodBelow);
        ar.value("joyBelow", c.joyBelow);
    } else if constexpr (std::is_same_v<Type, StartThreatCommand>) {
        ar.text("kind", c.kind);
        ar.value("points", c.points);
        ar.value("edge", c.edge);
    } else if constexpr (std::is_same_v<Type, QuestCommand>) {
        ar.text("action", c.action);
        ar.value("quest", c.quest);
        ar.text("kind", c.kind);
    } else if constexpr (std::is_same_v<Type, RerollColonistCommand>) {
        ar.value("slot", c.slot);
    } else if constexpr (std::is_same_v<Type, RepairGearCommand>) {
        ar.value("thing", c.thing);
        ar.value("repair", c.repair);
    } else if constexpr (std::is_same_v<Type, FitUpgradeCommand>) {
        ar.value("thing", c.thing);
        ar.text("part", c.part);
        ar.value("fit", c.fit);
    } else if constexpr (std::is_same_v<Type, AttuneCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("level", c.level);
    } else if constexpr (std::is_same_v<Type, LearnPowerCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("power", c.power);
    } else if constexpr (std::is_same_v<Type, CastPowerCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("power", c.power);
        ar.value("target", c.target);
        ar.group("cell", [&] { saveCell(ar, c.cell); });
        ar.value("player", c.player);
    } else if constexpr (std::is_same_v<Type, FastTravelCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("x", c.x);
        ar.value("y", c.y);
    } else if constexpr (std::is_same_v<Type, SkipNightCommand> || std::is_same_v<Type, CancelSkipCommand>) {
        // no fields
    } else if constexpr (std::is_same_v<Type, CaravanCommand>) {
        ar.text("action", c.action);
        ar.value("caravan", c.caravan);
        ar.value("tile", c.tile);
        ar.list("pawns", c.pawns, [&](Entity& e) { ar.value(nullptr, e); });
        ar.list("items", c.items, [&](Entity& e) { ar.value(nullptr, e); });
        if (ar.sectionVersion() >= 3) {  // W5
            ar.value("map", c.map);
        }
    } else if constexpr (std::is_same_v<Type, ArtilleryCommand>) {
        ar.text("action", c.action);
        ar.value("building", c.building);
        ar.value("pawn", c.pawn);
        ar.value("target", c.target);
        ar.value("x", c.x);
        ar.value("y", c.y);
    } else {
        // Nested, not one more else-if: MSVC stops at 128 nested blocks (C1061).
        if constexpr (std::is_same_v<Type, PodCommand>) {
            ar.text("action", c.action);
            ar.value("group", c.group);
            ar.list("pods", c.pods, [&](Entity& e) { ar.value(nullptr, e); });
            ar.list("pawns", c.pawns, [&](Entity& e) { ar.value(nullptr, e); });
            ar.list("items", c.items, [&](Entity& e) { ar.value(nullptr, e); });
            ar.value("tile", c.tile);
            ar.text("arrival", c.arrival);
            ar.value("x", c.x);
            ar.value("y", c.y);
        } else if constexpr (std::is_same_v<Type, LevelEarthCommand>) {
            auto* level = &c;
            ar.group("area", [&] { saveRect(ar, level->area); });
            ar.value("baseCm", level->baseCm);
        } else if constexpr (std::is_same_v<Type, CancelEarthworksCommand>) {
            auto* cancelEarth = &c;
            ar.group("area", [&] { saveRect(ar, cancelEarth->area); });
        } else if constexpr (std::is_same_v<Type, UnstuckCommand>) {
            ar.value("pawn", c.pawn);
        } else if constexpr (std::is_same_v<Type, SetRoofAreaCommand>) {
            ar.group("area", [&] { saveRect(ar, c.area); });
            ar.value("mark", c.mark);
            ar.require(c.mark <= 2, "the save file has a bad roof area mark");
        } else if constexpr (std::is_same_v<Type, MapCommand>) {
            ar.value("tile", c.tile);
            ar.text("command", c.command);
        } else if constexpr (std::is_same_v<Type, OutingCommand>) {
            ar.value("pawn", c.pawn);
            ar.value("x", c.x);
            ar.value("y", c.y);
        } else if constexpr (std::is_same_v<Type, MoveBuildingCommand>) {
            ar.value("thing", c.thing);
            ar.group("cell", [&] { saveCell(ar, c.cell); });
            ar.value("rot", c.rot);
            ar.value("cancel", c.cancel);
            ar.require(static_cast<int>(c.rot) <= static_cast<int>(Rot4::West), "the save file has a bad rotation");
        } else if constexpr (std::is_same_v<Type, DepartmentCommand>) {
            ar.value("action", c.action);
            ar.value("id", c.id);
            ar.value("pawn", c.pawn);
            ar.text("text", c.text);
            ar.value("value", c.value);
            ar.value("value2", c.value2);
            ar.require(static_cast<int>(c.action) <= static_cast<int>(DepartmentAction::Ratio), "the save file has a bad department command");
        } else if constexpr (std::is_same_v<Type, GatheringCommand>) {
            ar.value("action", c.action);
            ar.value("id", c.id);
            ar.text("text", c.text);
            ar.text("other", c.other);
            ar.value("thing", c.thing);
            ar.value("on", c.on);
            ar.require(static_cast<int>(c.action) <= static_cast<int>(GatheringAction::Now), "the save file has a bad gathering command");
        } else if constexpr (std::is_same_v<Type, WireCommand>) {
            ar.value("action", c.action);
            ar.group("a", [&] { saveCell(ar, c.a); });
            ar.group("b", [&] { saveCell(ar, c.b); });
            ar.value("wire", c.wire);
            ar.require(static_cast<int>(c.action) <= static_cast<int>(WireAction::Keep), "the save file has a bad wire command");
        } else if constexpr (std::is_same_v<Type, WaterOrderCommand>) {
            ar.text("action", c.action);
            ar.value("pawn", c.pawn);
            ar.value("boat", c.boat);
            ar.group("rect", [&] { saveRect(ar, c.rect); });
            ar.value("x", c.x);
            ar.value("y", c.y);
            ar.value("value", c.value);
            ar.text("item", c.item);
        } else if constexpr (std::is_same_v<Type, RoadCommand>) {
            ar.value("action", c.action);
            ar.text("kind", c.kind);
            ar.text("surface", c.surface);
            ar.text("pavement", c.pavement);
            ar.list("points", c.points, [&](float& v) { ar.value(nullptr, v); });
            ar.value("segment", c.segment);
            ar.value("x", c.x);
            ar.value("y", c.y);
            ar.value("on", c.on);
            ar.require(static_cast<int>(c.action) <= static_cast<int>(RoadAction::AutoRepair), "the save file has a bad road command");
        } else if constexpr (std::is_same_v<Type, GodModeCommand>) {
            ar.value("action", c.action);
            ar.value("pawn", c.pawn);
            ar.value("building", c.building);
            ar.text("recipe", c.recipe);
            ar.require(static_cast<int>(c.action) <= static_cast<int>(GodModeAction::Arm), "the save file has a bad god mode command");
        } else if constexpr (std::is_same_v<Type, ThingMarkCommand>) {
            ar.value("thing", c.thing);
            ar.value("mark", c.mark);
            ar.value("on", c.on);
            ar.require(static_cast<int>(c.mark) <= static_cast<int>(ThingMark::DestroyNest), "the save file has a bad thing mark");
        } else if constexpr (std::is_same_v<Type, SetRepairCommand>) {
            ar.value("thing", c.thing);
            ar.value("repair", c.repair);
        } else if constexpr (std::is_same_v<Type, DraftOrderCommand>) {
            ar.value("pawn", c.pawn);
            ar.value("target", c.target);
            ar.value("order", c.order);
            ar.require(static_cast<int>(c.order) <= static_cast<int>(DraftOrder::Arrest), "the save file has a bad drafted order");
        } else if constexpr (std::is_same_v<Type, PrioritizeWorkCommand>) {
            ar.value("pawn", c.pawn);
            ar.group("cell", [&] { saveCell(ar, c.cell); });
            if (ar.sectionVersion() >= 13) {  // "commands" section 13: the menu's task
                ar.text("task", c.task);
            }
        } else if constexpr (std::is_same_v<Type, JumpCommand>) {
            ar.value("pawn", c.pawn);
            if (ar.sectionVersion() >= 15) {  // "commands" section 15: the charged jump
                ar.value("charge", c.charge);
                ar.value("dx", c.dx);
                ar.value("dy", c.dy);
                ar.value("speed", c.speed);
            }
        } else if constexpr (std::is_same_v<Type, SlideCommand>) {
            ar.value("pawn", c.pawn);
        } else if constexpr (std::is_same_v<Type, CoverCommand>) {
            ar.value("pawn", c.pawn);
            ar.value("take", c.take);
        } else if constexpr (std::is_same_v<Type, CarryPawnCommand>) {
            ar.value("pawn", c.pawn);
            ar.value("target", c.target);
            ar.value("putDown", c.putDown);
        } else if constexpr (std::is_same_v<Type, ExecuteCommand>) {
            ar.value("pawn", c.pawn);
            ar.value("target", c.target);
            ar.value("mode", c.mode);
            ar.require(static_cast<uint8_t>(c.mode) <= 2, "the save file has a bad execution");
        } else if constexpr (std::is_same_v<Type, BodyLiesCommand>) {
            ar.value("pawn", c.pawn);
            ar.value("headX", c.headX);
            ar.value("headY", c.headY);
            ar.value("onBack", c.onBack);
            ar.value("ahead", c.ahead);
            ar.value("right", c.right);
            ar.value("height", c.height);
        } else if constexpr (std::is_same_v<Type, CoverAimCommand>) {
            ar.value("pawn", c.pawn);
            ar.value("aiming", c.aiming);
        } else if constexpr (std::is_same_v<Type, SetGaitCommand>) {
            ar.value("pawn", c.pawn);
            ar.value("gait", c.gait);
            ar.require(static_cast<uint8_t>(c.gait) < kGaitCount, "the save file has a gait that does not exist");
        } else {
            static_assert(kSaveNoSuchCommand<Type>, "save every command type here");
        }
    }
}

template <typename Ar>
void saveOutfitLook(Ar& ar, OutfitLook& look) {
    for (LookPick& pick : look.picks) {
        ar.text("look", pick.look);
        ar.value("colour", pick.colour);
    }
}

template <typename Ar>
void saveTradeLine(Ar& ar, TradeLine& l) {
    ar.text("thing", l.thing);
    ar.value("count", l.count);
}

template <typename Type>
inline constexpr bool kSaveIsTradeCommand = std::is_same_v<Type, DevEventCommand> || std::is_same_v<Type, CycloneCommand> || std::is_same_v<Type, MountCallCommand> || std::is_same_v<Type, VolcanoCommand> || std::is_same_v<Type, StartVisitCommand> || std::is_same_v<Type, TradeCommand> ||
                                            std::is_same_v<Type, AdjustGoodwillCommand> || std::is_same_v<Type, GiftCommand> || std::is_same_v<Type, AssaultCommand> ||
                                            std::is_same_v<Type, TradePersonCommand> ||
                                            std::is_same_v<Type, CommsCommand> || std::is_same_v<Type, ScannerCommand> ||
                                            std::is_same_v<Type, InventoryCommand> ||
                                            std::is_same_v<Type, SetOutfitFightGearCommand> || std::is_same_v<Type, SetOutfitLookCommand> ||
                                            std::is_same_v<Type, HideGearCommand> ||
                                            std::is_same_v<Type, GearChoiceCommand> || std::is_same_v<Type, RestoreZoneCommand> ||
                                            std::is_same_v<Type, ShieldCommand> || std::is_same_v<Type, SetDayLengthCommand> ||
                                            std::is_same_v<Type, SetWorkSquareCommand> ||
                                            std::is_same_v<Type, SetCombatOptionsCommand> || std::is_same_v<Type, FacilityCommand> ||
                                            std::is_same_v<Type, SpecialOrderCommand> ||
                                             std::is_same_v<Type, ClaimPlaceCommand> || std::is_same_v<Type, TravelToPointCommand> || std::is_same_v<Type, QuestTuningCommand> || std::is_same_v<Type, AbilityTuningCommand> ||
                                             std::is_same_v<Type, SquadCommand> || std::is_same_v<Type, PartyCommand> ||
                                             std::is_same_v<Type, CommanderCommand> || std::is_same_v<Type, AllyCommand> || std::is_same_v<Type, ConvoyCommand> || std::is_same_v<Type, TrafficCommand> ||
                                            std::is_same_v<Type, SleepCommand> || std::is_same_v<Type, SetLandingZoneCommand> ||
                                            std::is_same_v<Type, PatchCommand> || std::is_same_v<Type, SetAlertCommand> ||
                                            std::is_same_v<Type, FocusCommand> || std::is_same_v<Type, SetFightResponseCommand> ||
                                            std::is_same_v<Type, SetWorkGroupCommand> || std::is_same_v<Type, SetGrimeCommand> ||
                                            std::is_same_v<Type, EditColonistCommand> || std::is_same_v<Type, SetColonistTraitsCommand>;

// The trade commands, apart from saveCommand's long chain (MSVC stops at 128 nested else-ifs).
template <typename Ar, typename Type>
void saveTradeCommand(Ar& ar, Type& c) {
    if constexpr (std::is_same_v<Type, DevEventCommand>) {
        ar.value("action", c.action);
        ar.text("key", c.key);
        ar.value("points", c.points);
        ar.text("faction", c.wish.faction);
        ar.text("way", c.wish.way);
        ar.value("edge", c.wish.edge);
        ar.value("here", c.wish.hasCell);
        ar.group("cell", [&] { saveCell(ar, c.wish.cell); });
        ar.value("start", c.start);
        ar.value("record", c.record);
        ar.require(static_cast<int>(c.action) <= static_cast<int>(DevEventAction::ClearEnemies), "the save file has a bad event command");
    } else if constexpr (std::is_same_v<Type, MountCallCommand>) {
        ar.value("action", c.action);
        ar.value("mount", c.mount);
        ar.value("tile", c.tile);
        ar.value("animal", c.animal);
        ar.value("craft", c.craft);
        ar.value("viewX", c.viewX);
        ar.value("viewY", c.viewY);
        ar.require(static_cast<int>(c.action) <= static_cast<int>(MountCallAction::Forget), "the save file has a bad mount call");
    } else if constexpr (std::is_same_v<Type, CycloneCommand>) {
        ar.value("action", c.action);
        ar.value("id", c.id);
        ar.value("kind", c.kind);
        ar.value("x", c.x);
        ar.value("y", c.y);
        ar.value("dirX", c.dirX);
        ar.value("dirY", c.dirY);
        ar.value("core", c.core);
        ar.value("peak", c.peak);
        ar.value("travel", c.travel);
        ar.value("seconds", c.seconds);
        ar.value("crosses", c.crosses);
        ar.require(static_cast<int>(c.action) <= static_cast<int>(CycloneAction::End), "the save file has a bad storm command");
    } else if constexpr (std::is_same_v<Type, VolcanoCommand>) {
        ar.value("action", c.action);
        ar.value("power", c.power);
        ar.value("lava", c.lava);
        ar.value("bombs", c.bombs);
        ar.value("ash", c.ash);
        ar.value("warn", c.warn);
        ar.value("seconds", c.seconds);
        ar.value("x", c.x);
        ar.value("y", c.y);
        ar.value("dirX", c.dirX);
        ar.value("dirY", c.dirY);
        ar.value("length", c.length);
        ar.require(static_cast<int>(c.action) <= static_cast<int>(VolcanoAction::Freeze), "the save file has a bad volcano command");
    } else if constexpr (std::is_same_v<Type, StartVisitCommand>) {
        auto* visit = &c;
        ar.text("faction", visit->faction);
        ar.text("kind", visit->kind);
        ar.text("traderKind", visit->traderKind);
        ar.value("edge", visit->edge);
    } else if constexpr (std::is_same_v<Type, TradeCommand>) {
        auto* deal = &c;
        ar.value("visit", deal->visit);
        ar.value("negotiator", deal->negotiator);
        ar.list("buy", deal->buy, [&](TradeLine& l) { saveTradeLine(ar, l); });
        ar.list("sell", deal->sell, [&](TradeLine& l) { saveTradeLine(ar, l); });
        if (ar.sectionVersion() >= 4) {  // W6: trading on another map
            ar.value("map", deal->map);
        }
    } else if constexpr (std::is_same_v<Type, CommsCommand>) {
        ar.text("action", c.action);
        ar.text("faction", c.faction);
        ar.text("traderKind", c.traderKind);
        ar.value("negotiator", c.negotiator);
    } else if constexpr (std::is_same_v<Type, AdjustGoodwillCommand>) {
        auto* goodwill = &c;
        ar.text("faction", goodwill->faction);
        ar.value("delta", goodwill->delta);
    } else if constexpr (std::is_same_v<Type, AssaultCommand>) {
        ar.value("map", c.map);
        ar.text("action", c.action);
        ar.text("faction", c.faction);
    } else if constexpr (std::is_same_v<Type, AllyCommand>) {
        ar.value("map", c.map);
        ar.text("action", c.action);
        ar.text("faction", c.faction);
        ar.text("pay", c.pay);
        ar.value("size", c.size);
    } else if constexpr (std::is_same_v<Type, TrafficCommand>) {
        ar.value("map", c.map);
        ar.text("action", c.action);
        ar.value("on", c.on);
        ar.value("key", c.key);
    } else if constexpr (std::is_same_v<Type, ConvoyCommand>) {
        ar.value("map", c.map);
        ar.text("action", c.action);
        ar.value("visit", c.visit);
        ar.value("pawn", c.pawn);
        ar.value("carrier", c.carrier);
    } else if constexpr (std::is_same_v<Type, ScannerCommand>) {
        ar.value("building", c.building);
        ar.text("ore", c.ore);
    } else if constexpr (std::is_same_v<Type, InventoryCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("action", c.action);
        ar.value("item", c.item);
        ar.value("count", c.count);
    } else if constexpr (std::is_same_v<Type, SetOutfitLookCommand>) {
        ar.value("outfit", c.outfit);
        ar.value("female", c.female);
        saveOutfitLook(ar, c.look);
    } else if constexpr (std::is_same_v<Type, SetOutfitFightGearCommand>) {
        ar.value("outfit", c.outfit);
        ar.value("armourInBag", c.armourInBag);
        ar.value("clothesInBag", c.clothesInBag);
    } else if constexpr (std::is_same_v<Type, HideGearCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("hide", c.hide);
    } else if constexpr (std::is_same_v<Type, GearChoiceCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("action", c.action);
        ar.value("slot", c.slot);
        ar.value("value", c.value);
        ar.value("flags", c.flags);
        ar.require(static_cast<int>(c.action) < kGearChoiceActionCount && static_cast<int>(c.slot) < kWeaponSlotCount,
                   "the save file has a bad gear choice");
    } else if constexpr (std::is_same_v<Type, RestoreZoneCommand>) {
        ar.value("kind", c.kind);
        ar.list("cells", c.cells, [&](CellPos& cell) { saveCell(ar, cell); });
        ar.text("crop", c.crop);
        ar.value("priority", c.priority);
        ar.list("disallowed", c.disallowed, [&](std::string& name) { ar.text(nullptr, name); });
        ar.require(c.kind >= 0 && c.kind <= 2 && c.priority <= StoragePriority::Critical, "the save file has a bad zone to restore");
    } else if constexpr (std::is_same_v<Type, SetWorkSquareCommand>) {
        ar.value("half", c.half);
    } else if constexpr (std::is_same_v<Type, SetDayLengthCommand>) {
        ar.value("minutes", c.minutes);
    } else if constexpr (std::is_same_v<Type, TravelToPointCommand>) {
        ar.value("point", c.point);
    } else if constexpr (std::is_same_v<Type, ClaimPlaceCommand>) {
        ar.value("tile", c.tile);
        ar.group("cell", [&] { saveCell(ar, c.cell); });
    } else if constexpr (std::is_same_v<Type, QuestTuningCommand> || std::is_same_v<Type, AbilityTuningCommand>) {
        saveTuning(ar, c.set);
    } else if constexpr (std::is_same_v<Type, SetCombatOptionsCommand>) {
        ar.value("recoveryTurnLock", c.recoveryTurnLock);
        if (ar.sectionVersion() >= 16) {  // moving while attacking (sneed 2026-12-27)
            ar.value("swingMove", c.swingMove);
            ar.require(c.swingMove <= SwingMove::Free, "the save file has an impossible way of moving while attacking");
        }
        if (ar.sectionVersion() >= 17) {  // the timed parry (sneed 2026-12-29)
            ar.value("parry", c.parry);
        }
        if (ar.sectionVersion() >= 18) {  // hitstop and the late jump (sneed 2026-12-31)
            ar.value("hitStop", c.hitStop);
            ar.value("lateJump", c.lateJump);
            ar.require(c.hitStop >= 0.0f && c.hitStop <= 2.0f, "the save file has an impossible hitstop");
        }
    } else if constexpr (std::is_same_v<Type, SpecialOrderCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("action", c.action);
        ar.value("target", c.target);
    } else if constexpr (std::is_same_v<Type, FacilityCommand>) {
        ar.value("building", c.building);
        ar.text("action", c.action);
        ar.value("pawn", c.pawn);
    } else if constexpr (std::is_same_v<Type, CommanderCommand>) {
        ar.value("action", c.action);
        ar.list("pawns", c.pawns, [&](Entity& e) { ar.value(nullptr, e); });
        ar.group("cell", [&] { saveCell(ar, c.cell); });
        ar.text("style", c.style);
        ar.value("side", c.side);
        ar.require(static_cast<int>(c.action) <= static_cast<int>(CommanderAction::PlansOff), "the save file has a bad commander command");
    } else if constexpr (std::is_same_v<Type, SquadCommand>) {
        ar.value("action", c.action);
        ar.list("pawns", c.pawns, [&](Entity& e) { ar.value(nullptr, e); });
        ar.value("goal", c.goal);
        ar.group("cell", [&] { saveCell(ar, c.cell); });
        ar.value("hasFacing", c.hasFacing);
        ar.group("facing", [&] { saveCell(ar, c.facing); });
        ar.value("radius", c.radius);
        ar.value("guard", c.guard);
        ar.value("formation", c.formation);
        ar.value("spacing", c.spacing);
        ar.value("group", c.group);
        ar.require(static_cast<int>(c.action) <= static_cast<int>(SquadAction::SetGroup) && c.goal <= 5 && c.formation <= 4,
                   "the save file has a bad squad command");
    } else if constexpr (std::is_same_v<Type, PartyCommand>) {
        ar.value("action", c.action);
        ar.list("pawns", c.pawns, [&](Entity& e) { ar.value(nullptr, e); });
        ar.value("map", c.map);
        ar.value("group", c.group);
        ar.value("on", c.on);
        ar.require(static_cast<int>(c.action) <= static_cast<int>(PartyAction::SendHome), "the save file has a bad party command");
    } else if constexpr (std::is_same_v<Type, SleepCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("bed", c.bed);
        ar.value("wake", c.wake);
    } else if constexpr (std::is_same_v<Type, SetLandingZoneCommand>) {
        ar.group("area", [&] { saveRect(ar, c.area); });
        ar.value("add", c.add);
    } else if constexpr (std::is_same_v<Type, PatchCommand>) {
        ar.value("pawn", c.pawn);
    } else if constexpr (std::is_same_v<Type, SetAlertCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("alert", c.alert);
    } else if constexpr (std::is_same_v<Type, FocusCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("target", c.target);
        ar.value("mode", c.mode);
        ar.require(c.mode <= FocusMode::Right, "the save file has a bad focus mode");
        if (ar.sectionVersion() >= 6) {  // Tab and flicks take the view (sneed 2026-11-19)
            ar.value("viewX", c.viewX);
            ar.value("viewY", c.viewY);
            ar.value("anySide", c.anySide);
        }
    } else if constexpr (std::is_same_v<Type, SetFightResponseCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("response", c.response);
        ar.require(c.response <= FightResponse::Ignore, "the save file has a bad fight response");
    } else if constexpr (std::is_same_v<Type, SetWorkGroupCommand>) {
        ar.value("pawn", c.pawn);
        ar.text("group", c.group);
    } else if constexpr (std::is_same_v<Type, SetGrimeCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("dirtLegs", c.dirtLegs);
        ar.value("dirtBody", c.dirtBody);
    } else if constexpr (std::is_same_v<Type, EditColonistCommand>) {
        ar.value("slot", c.slot);
        ar.text("firstName", c.firstName);
        ar.text("nickName", c.nickName);
        ar.text("lastName", c.lastName);
        ar.value("female", c.female);
        ar.value("setCreator", c.setCreator);
        ar.text("creator", c.creator);
    } else if constexpr (std::is_same_v<Type, SetColonistTraitsCommand>) {
        ar.value("slot", c.slot);
        ar.text("traits", c.traits);
        ar.value("randomize", c.randomize);
        ar.value("roll", c.roll);
    } else if constexpr (std::is_same_v<Type, ShieldCommand>) {
        ar.value("pawn", c.pawn);
        ar.value("up", c.up);
        ar.value("hasDir", c.hasDir);
        ar.value("dirX", c.dirX);
        ar.value("dirY", c.dirY);
    } else if constexpr (std::is_same_v<Type, TradePersonCommand>) {
        ar.value("visit", c.visit);
        ar.value("negotiator", c.negotiator);
        ar.value("pawn", c.pawn);
        ar.value("buy", c.buy);
        ar.value("map", c.map);
    } else {
        static_assert(std::is_same_v<Type, GiftCommand>, "save every trade command here");
        auto* gift = &c;
        ar.value("visit", gift->visit);
        ar.list("items", gift->items, [&](TradeLine& l) { saveTradeLine(ar, l); });
        if (ar.sectionVersion() >= 4) {
            ar.value("map", gift->map);
        }
    }
}

template <typename Ar>
void saveCommand(Ar& ar, Command& command, SaveCommandNames* names) {
    if (names != nullptr) {
        uint16_t type = 0;
        if constexpr (!Ar::kReading) {
            type = names->indexOfType[command.index()];
        }
        ar.value("type", type);
        if constexpr (Ar::kReading) {
            if (type >= names->blanks.size()) {
                ar.require(false, "the save file has a command of a type it doesn't name");
                return;
            }
            command = names->blanks[type];
        }
    } else {
        // Formats 6 to 19, read only: the type's place in the variant as it was then.
        uint8_t type = static_cast<uint8_t>(command.index());
        ar.value("type", type);
        if constexpr (Ar::kReading) {
            switch (type) {
                case 0: command = SpawnThingCommand{}; break;
                case 1: command = DestroyThingCommand{}; break;
                case 2: command = DamagePawnCommand{}; break;
                case 3: command = TendPawnCommand{}; break;
                case 4: command = SetWorkPriorityCommand{}; break;
                case 5: command = CreateStockpileCommand{}; break;
                case 6: command = RemoveZoneCellsCommand{}; break;
                case 7: command = SetStockpilePriorityCommand{}; break;
                case 8: command = SetStockpileAllowedCommand{}; break;
                case 9: command = OrderHaulCommand{}; break;
                case 10: command = ControlPawnCommand{}; break;
                case 11: command = DirectMoveCommand{}; break;
                case 12: command = SetScheduleCommand{}; break;
                case 13: command = AssignBedCommand{}; break;
                case 14: command = PlaceBlueprintCommand{}; break;
                case 15: command = CancelBuildCommand{}; break;
                case 16: command = DeconstructCommand{}; break;
                case 17: command = EquipCommand{}; break;
                case 18: command = ShootCommand{}; break;
                case 19: command = SetStanceCommand{}; break;
                case 20: command = DesignateCommand{}; break;
                case 21: command = CancelDesignationsCommand{}; break;
                case 22: command = DraftCommand{}; break;
                case 23: command = MoveOrderCommand{}; break;
                case 24: command = AttackOrderCommand{}; break;
                case 25: command = SetFactionCommand{}; break;
                case 26: command = SetLineageCommand{}; break;
                case 27: command = ReloadCommand{}; break;
                case 28: command = AddBillCommand{}; break;
                case 29: command = RemoveBillCommand{}; break;
                case 30: command = SetBillCommand{}; break;
                case 31: command = HandsOnCommand{}; break;
                default: ar.require(false, "the save file names a command this build doesn't know"); return;
            }
            // A format older than the command that was added in it can't contain it.
            ar.require((type < 10 || ar.version() >= 7) && (type < 12 || ar.version() >= 8) &&
                           (type < 14 || ar.version() >= 10) && (type < 17 || ar.version() >= 12) && (type < 20 || ar.version() >= 14) &&
                           (type < 22 || ar.version() >= 15) && (type < 26 || ar.version() >= 16) &&
                           (type < 27 || ar.version() >= 17) && (type < 28 || ar.version() >= 18) && (type < 31 || ar.version() >= 19),
                       "the save file names a command this build doesn't know");
        }
    }
    ar.note("name", commandName(command));
    std::visit(
        [&](auto& c) {
            using Type = std::decay_t<decltype(c)>;
            if constexpr (std::is_same_v<Type, SpawnThingCommand>) {
                auto* spawn = &c;
                ar.text("def", spawn->def);
                ar.group("cell", [&] { saveCell(ar, spawn->cell); });
                ar.value("count", spawn->count);
                ar.value("rot", spawn->rot);
                ar.require(static_cast<int>(spawn->rot) <= static_cast<int>(Rot4::West), "the save file has a bad rotation");
            } else if constexpr (std::is_same_v<Type, DestroyThingCommand>) {
                auto* destroy = &c;
                ar.value("thing", destroy->thing);
            } else if constexpr (std::is_same_v<Type, DamagePawnCommand>) {
                auto* damage = &c;
                ar.value("pawn", damage->pawn);
                ar.text("damageType", damage->damageType);
                ar.value("amount", damage->amount);
                ar.value("part", damage->part);
            } else if constexpr (std::is_same_v<Type, TendPawnCommand>) {
                auto* tend = &c;
                ar.value("pawn", tend->pawn);
                ar.value("quality", tend->quality);
            } else if constexpr (std::is_same_v<Type, SetWorkPriorityCommand>) {
                auto* work = &c;
                ar.value("pawn", work->pawn);
                ar.text("workType", work->workType);
                ar.value("priority", work->priority);
            } else if constexpr (std::is_same_v<Type, CreateStockpileCommand>) {
                auto* create = &c;
                ar.group("area", [&] { saveRect(ar, create->area); });
                ar.value("priority", create->priority);
                ar.require(create->priority <= StoragePriority::Critical, "the save file has a bad storage priority");
            } else if constexpr (std::is_same_v<Type, RemoveZoneCellsCommand>) {
                auto* remove = &c;
                ar.group("area", [&] { saveRect(ar, remove->area); });
            } else if constexpr (std::is_same_v<Type, SetStockpilePriorityCommand>) {
                auto* priority = &c;
                ar.value("zone", priority->zone);
                ar.value("priority", priority->priority);
                ar.require(priority->priority <= StoragePriority::Critical, "the save file has a bad storage priority");
            } else if constexpr (std::is_same_v<Type, SetStockpileAllowedCommand>) {
                auto* allowed = &c;
                ar.value("zone", allowed->zone);
                ar.text("def", allowed->def);
                ar.value("allowed", allowed->allowed);
            } else if constexpr (std::is_same_v<Type, OrderHaulCommand>) {
                auto* haul = &c;
                ar.value("pawn", haul->pawn);
                ar.value("thing", haul->thing);
            } else if constexpr (std::is_same_v<Type, ControlPawnCommand>) {
                auto* control = &c;
                ar.value("pawn", control->pawn);
            } else if constexpr (std::is_same_v<Type, DirectMoveCommand>) {
                auto* move = &c;
                ar.value("pawn", move->pawn);
                ar.value("x", move->x);
                ar.value("y", move->y);
            } else if constexpr (std::is_same_v<Type, SetScheduleCommand>) {
                auto* schedule = &c;
                ar.value("pawn", schedule->pawn);
                ar.value("hour", schedule->hour);
                ar.value("kind", schedule->kind);
                ar.require(schedule->kind <= ScheduleKind::Sleep, "the save file has a bad schedule kind");
            } else if constexpr (std::is_same_v<Type, AssignBedCommand>) {
                auto* assign = &c;
                ar.value("bed", assign->bed);
                ar.value("pawn", assign->pawn);
            } else if constexpr (std::is_same_v<Type, PlaceBlueprintCommand>) {
                auto* place = &c;
                ar.text("def", place->def);
                ar.text("stuff", place->stuff);
                ar.group("cell", [&] { saveCell(ar, place->cell); });
                ar.value("rot", place->rot);
                ar.require(static_cast<int>(place->rot) <= static_cast<int>(Rot4::West), "the save file has a bad rotation");
            } else if constexpr (std::is_same_v<Type, CancelBuildCommand>) {
                auto* cancel = &c;
                ar.value("thing", cancel->thing);
            } else if constexpr (std::is_same_v<Type, DeconstructCommand>) {
                auto* deconstruct = &c;
                ar.value("thing", deconstruct->thing);
            } else if constexpr (std::is_same_v<Type, EquipCommand>) {
                auto* equip = &c;
                ar.value("pawn", equip->pawn);
                ar.value("item", equip->item);
            } else if constexpr (std::is_same_v<Type, ShootCommand>) {
                auto* shoot = &c;
                ar.value("pawn", shoot->pawn);
                ar.value("target", shoot->target);
                ar.value("x", shoot->x);
                ar.value("y", shoot->y);
                ar.value("z", shoot->z);
                ar.value("player", shoot->player);
                if (ar.sectionVersion() >= 5) {  // the crosshair on a drawn body (docs/design/aiming.md)
                    ar.value("aimPawn", shoot->aimPawn);
                    ar.value("aimPart", shoot->aimPart);
                    ar.value("aimDx", shoot->aimDx);
                    ar.value("aimDy", shoot->aimDy);
                    ar.value("aimUp", shoot->aimUp);
                }
                if (ar.sectionVersion() >= 7) {  // a charged gun's held trigger
                    ar.value("charge", shoot->charge);
                }
            } else if constexpr (std::is_same_v<Type, SetStanceCommand>) {
                auto* stance = &c;
                ar.value("pawn", stance->pawn);
                ar.value("stance", stance->stance);
                ar.require(static_cast<int>(stance->stance) <= static_cast<int>(Stance::Prone), "the save file has a bad stance");
            } else if constexpr (std::is_same_v<Type, DesignateCommand>) {
                auto* designate = &c;
                ar.group("area", [&] { saveRect(ar, designate->area); });
                ar.value("kind", designate->kind);
                ar.require(designate->kind >= DesignationKind::Mine && designate->kind <= DesignationKind::RemoveCeiling,
                       "the save file has a bad designation kind");
                if (ar.sectionVersion() >= 8) {  // Chop marks only the trees (sneed 2026-11-24)
                    ar.value("treesOnly", designate->treesOnly);
                }
            } else if constexpr (std::is_same_v<Type, CancelDesignationsCommand>) {
                auto* cancelMarks = &c;
                ar.group("area", [&] { saveRect(ar, cancelMarks->area); });
                ar.value("kind", cancelMarks->kind);
                ar.require(cancelMarks->kind <= DesignationKind::RemoveCeiling, "the save file has a bad designation kind");
            } else if constexpr (std::is_same_v<Type, DraftCommand>) {
                auto* draft = &c;
                ar.value("pawn", draft->pawn);
                ar.value("drafted", draft->drafted);
            } else if constexpr (std::is_same_v<Type, MoveOrderCommand>) {
                auto* moveOrder = &c;
                ar.value("pawn", moveOrder->pawn);
                ar.group("cell", [&] { saveCell(ar, moveOrder->cell); });
            } else if constexpr (std::is_same_v<Type, AttackOrderCommand>) {
                auto* attack = &c;
                ar.value("pawn", attack->pawn);
                ar.value("target", attack->target);
            } else if constexpr (std::is_same_v<Type, SetFactionCommand>) {
                auto* faction = &c;
                ar.value("pawn", faction->pawn);
                ar.value("faction", faction->faction);
            } else if constexpr (std::is_same_v<Type, SetLineageCommand>) {
                auto* lineage = &c;
                ar.value("pawn", lineage->pawn);
                ar.text("lineage", lineage->lineage);
            } else if constexpr (std::is_same_v<Type, ReloadCommand>) {
                auto* reload = &c;
                ar.value("pawn", reload->pawn);
            } else if constexpr (std::is_same_v<Type, AddBillCommand>) {
                auto* addBill = &c;
                ar.value("building", addBill->building);
                ar.text("recipe", addBill->recipe);
                ar.value("mode", addBill->mode);
                ar.require(addBill->mode <= BillMode::Forever, "the save file has a bad bill mode");
                ar.value("count", addBill->count);
            } else if constexpr (std::is_same_v<Type, RemoveBillCommand>) {
                auto* removeBill = &c;
                ar.value("building", removeBill->building);
                ar.value("bill", removeBill->bill);
            } else if constexpr (std::is_same_v<Type, SetBillCommand>) {
                auto* setBill = &c;
                ar.value("building", setBill->building);
                ar.value("bill", setBill->bill);
                ar.value("mode", setBill->mode);
                ar.require(setBill->mode <= BillMode::Forever, "the save file has a bad bill mode");
                ar.value("count", setBill->count);
                ar.value("suspended", setBill->suspended);
            } else if constexpr (std::is_same_v<Type, PlaceFloorCommand>) {
                auto* place = &c;
                ar.group("area", [&] { saveRect(ar, place->area); });
                ar.text("floor", place->floor);
            } else if constexpr (std::is_same_v<Type, AddFilthCommand>) {
                auto* add = &c;
                ar.group("cell", [&] { saveCell(ar, add->cell); });
                ar.text("kind", add->kind);
                ar.value("layers", add->layers);
            } else if constexpr (std::is_same_v<Type, HandsOnCommand>) {
                auto* hands = &c;
                ar.value("pawn", hands->pawn);
                ar.value("mode", hands->mode);
                ar.require(hands->mode <= HandsOnMode::Stop, "the save file has a bad hands-on mode");
                ar.value("thing", hands->thing);
                ar.group("cell", [&] { saveCell(ar, hands->cell); });
            } else if constexpr (std::is_same_v<Type, FlickCommand>) {
                ar.value("thing", c.thing);
                ar.value("on", c.on);
            } else if constexpr (std::is_same_v<Type, ShortCircuitCommand>) {
                ar.value("thing", c.thing);
            } else if constexpr (std::is_same_v<Type, SetBillOptionsCommand>) {
                ar.value("building", c.building);
                ar.value("bill", c.bill);
                ar.value("skillMin", c.skillMin);
                ar.value("skillMax", c.skillMax);
                ar.value("radius", c.radius);
                ar.value("storeZone", c.storeZone);
                if (ar.sectionVersion() >= 2) {
                    ar.value("countZone", c.countZone);
                }
                ar.value("unpauseAt", c.unpauseAt);
                ar.list("disallowed", c.disallowed, [&](std::string& name) { ar.text(nullptr, name); });
            } else if constexpr (std::is_same_v<Type, MoveBillCommand>) {
                ar.value("building", c.building);
                ar.value("bill", c.bill);
                ar.value("index", c.index);
            } else if constexpr (std::is_same_v<Type, SetThermostatCommand>) {
                ar.value("building", c.building);
                ar.value("celsius", c.celsius);
                ar.value("clear", c.clear);
            } else if constexpr (std::is_same_v<Type, ClimbCommand>) {
                ar.value("pawn", c.pawn);
                ar.value("dx", c.dx);
                ar.value("dy", c.dy);
            } else if constexpr (std::is_same_v<Type, AddOperationCommand>) {
                ar.value("pawn", c.pawn);
                ar.text("recipe", c.recipe);
                ar.value("part", c.part);
            } else if constexpr (std::is_same_v<Type, RemoveOperationCommand>) {
                ar.value("pawn", c.pawn);
                ar.value("operation", c.operation);
            } else if constexpr (std::is_same_v<Type, SetRefuelCommand>) {
                auto* refuel = &c;
                ar.value("building", refuel->building);
                ar.value("autoRefuel", refuel->autoRefuel);
                ar.value("fillNow", refuel->fillNow);
            } else if constexpr (std::is_same_v<Type, SetResearchCommand> || std::is_same_v<Type, UnlockResearchCommand>) {
                ar.text("project", c.project);
            } else if constexpr (std::is_same_v<Type, ThrowCommand>) {
                ar.value("pawn", c.pawn);
                ar.text("item", c.item);
                ar.value("target", c.target);
                ar.value("x", c.x);
                ar.value("y", c.y);
                ar.value("player", c.player);
            } else if constexpr (std::is_same_v<Type, ExplodeCommand>) {
                ar.value("x", c.x);
                ar.value("y", c.y);
                ar.value("radius", c.radius);
                ar.value("damage", c.damage);
                ar.text("damageType", c.damageType);
                ar.value("penetration", c.penetration);
                if (ar.sectionVersion() >= 14) {  // the shell that burst, for its gas (docs/design/gas.md)
                    ar.text("projectile", c.projectile);
                }
            } else if constexpr (kSaveIsTradeCommand<Type>) {
                saveTradeCommand(ar, c);
            } else {
                saveCommandTail(ar, c);
            }
        },
        command);
}

template <typename Ar>
void saveSettings(Ar& ar, SimSettings& s) {
    ar.value("seed", s.seed);
    ar.value("mapSize", s.mapSize);
    ar.value("pawns", s.pawns);
    ar.value("items", s.items);
    ar.value("flatMap", s.flatMap);
    ar.text("pawnDef", s.pawnDef);
    ar.text("haulItemDef", s.haulItemDef);
    ar.value("checkpointEvery", s.checkpointEvery);
    if (ar.version() >= 2) {
        ar.value("pathBudget", s.pathBudget);
    }
    if (ar.version() >= 4) {
        ar.text("scenario", s.scenario);
    }
}

template <typename Ar>
void saveColonist(Ar& ar, Colonist& c) {
    ar.text("firstName", c.firstName);
    ar.text("nickName", c.nickName);
    ar.text("lastName", c.lastName);
    ar.value("female", c.female);
    ar.value("age", c.age);
    if constexpr (Ar::kReading) {
        c.age = std::max(kAdultAge, c.age);
    }
    ar.text("childhood", c.childhood);
    ar.text("adulthood", c.adulthood);
    ar.list("traits", c.traits, [&](TraitRecord& t) {
        ar.text("def", t.def);
        ar.value("degree", t.degree);
    });
    ar.list("skills", c.skills, [&](SkillRecord& s) {
        ar.text("def", s.def);
        ar.value("level", s.level);
        ar.value("passion", s.passion);
        ar.value("xp", s.xp);
        if (ar.sectionVersion() >= 2) {
            ar.value("xpToday", s.xpToday);
        }
        ar.value("disabled", s.disabled);
        if (ar.sectionVersion() >= 4) {  // trait points: skill traits' bonus levels
            ar.value("bonus", s.bonus);
        }
        ar.require(static_cast<int>(s.passion) <= static_cast<int>(Passion::Major), "the save file has a bad passion");
    });
    ar.list("disabledWorkTags", c.disabledWorkTags, [&](std::string& tag) { ar.text(nullptr, tag); });
    ar.value("protagonist", c.protagonist);
    if (ar.sectionVersion() >= 3) {  // the Work tab's work groups
        ar.text("workGroup", c.workGroup);
    }
}

template <typename Ar>
void saveLooksColor(Ar& ar, const char* name, LooksColor& c) {
    ar.group(name, [&] {
        ar.value("r", c.r);
        ar.value("g", c.g);
        ar.value("b", c.b);
    });
}

template <typename Ar>
void saveLooks(Ar& ar, PawnLooks& l) {
    ar.text("lineage", l.lineage);
    ar.value("female", l.female);
    ar.value("body", l.body);
    ar.require(static_cast<int>(l.body) <= static_cast<int>(BodyType::Hulk), "the save file has a bad body type");
    ar.value("weight", l.weight);
    ar.value("height", l.height);
    ar.value("melanin", l.melanin);
    ar.require(l.weight >= -1.0f && l.weight <= 1.0f && l.height > 0.0f && l.height < 10.0f, "the save file has impossible looks");
    saveLooksColor(ar, "naturalHair", l.naturalHair);
    saveLooksColor(ar, "skin", l.skin);
    saveLooksColor(ar, "hair", l.hair);
    if (ar.sectionVersion() >= 2) {  // V1: faces, hair styles and marks
        ar.value("faceShape", l.faceShape);
        ar.value("brow", l.brow);
        ar.value("nose", l.nose);
        ar.value("jaw", l.jaw);
        saveLooksColor(ar, "eyes", l.eyes);
        ar.text("hairStyle", l.hairStyle);
        ar.text("naturalBeard", l.naturalBeard);
        ar.text("beard", l.beard);
        ar.value("naturalBodyHair", l.naturalBodyHair);
        ar.value("bodyHair", l.bodyHair);
        if (ar.sectionVersion() >= 3) {  // a name for pawns with no Colonist record (focus HP bar, kill feed)
            ar.text("name", l.name);
        }
        if (ar.sectionVersion() >= 4) {  // the character creator's look (docs/design/new-game.md)
            ar.text("creator", l.creator);
        }
        if (ar.sectionVersion() >= 5) {  // the whole range of builds (docs/design/body-builds.md)
            ar.value("builds", l.builds);
        }
        ar.require(l.faceShape >= 0.0f && l.faceShape <= 1.0f && l.brow >= 0.0f && l.brow <= 1.0f && l.nose >= 0.0f &&
                       l.nose <= 1.0f && l.jaw >= 0.0f && l.jaw <= 1.0f && l.bodyHair >= 0.0f && l.bodyHair <= 1.0f &&
                       l.naturalBodyHair >= 0.0f && l.naturalBodyHair <= 1.0f,
                   "the save file has an impossible face");
        for (std::vector<LooksMark>* marks : {&l.tattoos, &l.scars}) {
            ar.list(marks == &l.tattoos ? "tattoos" : "scars", *marks, [&](LooksMark& m) {
                ar.value("region", m.region);
                ar.require(static_cast<int>(m.region) < kBodyRegionCount, "the save file has a mark on no body region");
                ar.value("style", m.style);
                ar.value("u", m.u);
                ar.value("v", m.v);
                ar.value("size", m.size);
            });
        }
    }
}

template <typename Ar>
void saveThingPart(Ar& ar, SaveThing& t) {
    ar.text("def", t.def);
    ar.value("category", t.category);
    ar.require(static_cast<int>(t.category) <= static_cast<int>(ThingCategory::Pawn),
               "the save file has a bad thing category");

}

template <typename Ar>
void savePositionPart(Ar& ar, Position& p) {
    ar.value("x", p.x);
    ar.value("y", p.y);
    ar.value("level", p.level);

}

template <typename Ar>
void saveFootprintPart(Ar& ar, Footprint& f) {
    ar.value("sizeX", f.sizeX);
    ar.value("sizeY", f.sizeY);
    ar.value("blocksMovement", f.blocksMovement);
    ar.value("isDoor", f.isDoor);
    ar.value("obstacleDm", f.obstacleDm);
    ar.group("origin", [&] { saveCell(ar, f.origin); });
    ar.value("rotation", f.rotation);
    ar.require(f.sizeX >= 1 && f.sizeX <= 256 && f.sizeY >= 1 && f.sizeY <= 256,
               "the save file has a building of impossible size");
    ar.require(static_cast<int>(f.rotation) <= static_cast<int>(Rot4::West), "the save file has a bad rotation");

}

template <typename Ar>
void saveStackPart(Ar& ar, StackCount& s) {
    ar.value("count", s.count);
}

template <typename Ar>
void saveHitPointsPart(Ar& ar, HitPoints& hp) {
    ar.value("current", hp.current);
    ar.value("max", hp.max);

}

template <typename Ar>
void saveMoverPart(Ar& ar, Mover& m, const std::optional<Position>& position) {
    ar.value("metresPerStep", m.metresPerStep);
    ar.list("path", m.path, [&](CellPos& c) { saveCell(ar, c); });
    uint64_t next = m.next;
    ar.value("next", next);
    m.next = static_cast<size_t>(next);
    // (`next` may lie past the end: a path cleared under a walking pawn leaves it there, which means arrived. Refusing it
    // made saves from the middle of a battle that never loaded again.)
    if (ar.version() >= 3) {
        ar.value("vx", m.vx);
        ar.value("vy", m.vy);
        ar.value("fromX", m.fromX);
        ar.value("fromY", m.fromY);
        ar.value("blockedSteps", m.blockedSteps);
        ar.value("ghostSteps", m.ghostSteps);
        ar.value("heldSteps", m.heldSteps);
        ar.value("gaveUp", m.gaveUp);
        if (ar.sectionVersion() >= 2) {  // M2: stairs and ladders
            ar.value("climbed", m.climbed);
        }
        if (ar.sectionVersion() >= 3) {  // the stuck watchdog (docs/design/earthworks.md)
            ar.value("stuckSteps", m.stuckSteps);
            ar.value("phaseSteps", m.phaseSteps);
            ar.value("stuckX", m.stuckX);
            ar.value("stuckY", m.stuckY);
        }
    } else if (position) {
        // Older saves: a pawn mid-walk sets off along the line from where it stands.
        m.fromX = position->x;
        m.fromY = position->y;
    }

}

template <typename Ar>
void saveWorkerPart(Ar& ar, SaveWorker& w) {
    Job& job = w.job;
    ar.value("job", job.type);
    ar.require(job.type <= JobType::Last, "the save file has a bad job");
    ar.require(job.type <= JobType::HarvestPlant || ar.version() >= 18, "the save file has a bad job");
    ar.require(job.type <= JobType::LayDown || ar.version() >= 10, "the save file has a bad job");
    ar.require(job.type <= JobType::Deconstruct || ar.version() >= 14, "the save file has a bad job");
    ar.value("thing", job.thing);
    ar.group("cell", [&] { saveCell(ar, job.cell); });
    ar.value("count", job.count);
    if (ar.version() >= 8) {
        ar.value("chair", job.chair);
    }
    if (ar.version() >= 10) {
        ar.value("site", job.site);
        ar.value("progress", job.progress);
        ar.require(job.progress >= 0.0f && job.progress < 1.0e9f, "the save file has an impossible job progress");
    }
    if (ar.version() >= 18) {
        ar.value("bill", job.bill);
        ar.list("picks", job.picks, [&](BillPick& pick) {
            ar.value("item", pick.item);
            ar.value("count", pick.count);
            ar.require(pick.count > 0 && pick.count <= 100000, "the save file has an impossible ingredient count");
        });
        ar.list("used", w.used, [&](SaveBillUsed& used) {
            ar.text("def", used.def);
            ar.value("count", used.count);
            ar.require(used.count > 0 && used.count <= 100000, "the save file has an impossible ingredient count");
        });
        ar.require(job.picks.size() < 12, "the save file has a bill job with too many ingredients");
    }
    ar.text("workType", w.workType);
    ar.value("forced", job.forced);
    if (ar.version() >= 19) {
        ar.value("handsOn", job.handsOn);
        ar.require(job.handsOn <= 2, "the save file has a bad hands-on state");
    }
    ar.value("step", job.step);
    ar.require(job.step < std::max(1, jobStepCount(job.type)), "the save file has a job past its last step");
    ar.value("walk", job.walk);
    ar.require(job.walk <= 3, "the save file has a bad walk state");
    ar.value("repaths", job.repaths);
    ar.value("startedAt", job.startedAt);
    ar.value("until", job.until);
    ar.value("pathSlot", job.path.slot);
    ar.value("pathSerial", job.path.serial);
    ar.list("avoid", w.avoid, [&](AvoidTarget& a) {
        ar.value("thing", a.target.thing);
        ar.group("cell", [&] { saveCell(ar, a.target.cell); });
        ar.value("until", a.until);
    });
    ar.require(w.avoid.size() <= JobSystem::kMaxAvoid, "the save file has a worker with too long a memory");

}

template <typename Ar>
void saveColonistPart(Ar& ar, Colonist& c) {
    saveColonist(ar, c);
}

template <typename Ar>
void saveHealthPart(Ar& ar, SaveHealth& h) {
    ar.value("protagonist", h.protagonist);
    ar.value("rest", h.rest);
    ar.require(static_cast<int>(h.rest) <= static_cast<int>(RestKind::HospitalBed), "the save file has a bad rest kind");
    ar.list("injuries", h.injuries, [&](SaveInjury& i) {
        ar.value("part", i.part);
        ar.text("hediff", i.hediff);
        ar.value("severity", i.severity);
        ar.value("tendQuality", i.tendQuality);
        if (ar.sectionVersion() >= 3) {
            ar.value("peak", i.peak);
            ar.require(i.peak >= 0.0f && i.peak < 1.0e6f, "the save file has an impossible injury");
        }
        if (ar.sectionVersion() >= 4) {
            ar.value("infectAt", i.infectAt);
            ar.require(i.infectAt >= -1, "the save file has an impossible infection time");
        }
        ar.require(i.severity >= 0.0f && i.severity < 1.0e6f, "the save file has an impossible injury");
        ar.require(i.tendQuality >= -1.0f && i.tendQuality < 1.0e3f, "the save file has an impossible tend quality");
    });
    ar.list("missing", h.missing, [&](MissingPart& m) {
        ar.value("part", m.part);
        ar.value("tendQuality", m.tendQuality);
        ar.require(m.tendQuality >= -2.0f && m.tendQuality < 1.0e3f, "the save file has an impossible tend quality");
    });
    if (ar.sectionVersion() >= 5) {
        ar.list("added", h.added, [&](SaveAddedPart& a) {
            ar.value("part", a.part);
            ar.text("hediff", a.hediff);
        });
    }
    ar.value("bloodLoss", h.bloodLoss);
    ar.require(h.bloodLoss >= 0.0f && h.bloodLoss <= 1000.0f, "the save file has impossible blood loss");
    if (ar.sectionVersion() >= 2) {
        ar.list("environment", h.environment, [&](SaveEnvironmentHediff& env) {
            ar.text("hediff", env.hediff);
            ar.value("severity", env.severity);
            ar.require(env.severity > 0.0f && env.severity < 1.0e3f, "the save file has an impossible environment hediff");
        });
    }
    if (ar.sectionVersion() >= 4) {
        ar.list("diseases", h.diseases, [&](SaveDisease& d) {
            ar.text("hediff", d.hediff);
            ar.value("severity", d.severity);
            ar.value("tendQuality", d.tendQuality);
            ar.value("tendedUntil", d.tendedUntil);
            ar.value("tendTotal", d.tendTotal);
            ar.value("part", d.part);
            ar.require(d.severity > 0.0f && d.severity <= 1.0f, "the save file has an impossible disease");
            ar.require(d.tendQuality >= -1.0f && d.tendQuality < 1.0e3f, "the save file has an impossible tend quality");
            ar.require(d.part >= -1 && d.part < 4096, "the save file has a disease on an impossible body part");
        });
        ar.list("immunities", h.immunities, [&](SaveImmunity& m) {
            ar.text("hediff", m.hediff);
            ar.value("level", m.level);
            ar.require(m.level >= 0.0f && m.level <= 1.0f, "the save file has an impossible immunity");
        });
    }
    ar.value("dead", h.dead);
    ar.value("cause", h.cause);
    ar.require(static_cast<int>(h.cause) <= static_cast<int>(DeathCause::PutToDeath), "the save file has a bad cause of death");
    if (ar.sectionVersion() >= 6) {
        ar.value("downed", h.downed);
        ar.value("dirty", h.dirty);
    }
    if (ar.sectionVersion() >= 7) {
        ar.value("bleedStoppedAt", h.bleedStoppedAt);
        ar.require(h.bleedStoppedAt >= -1, "the save file has an impossible bleeding time");
    }
    if (ar.sectionVersion() >= 8) {
        ar.list("zoneHurtAt", h.zoneHurtAt, [&](int64_t& at) { ar.value(nullptr, at); });
        ar.require(h.zoneHurtAt.size() <= 64, "the save file has too many body zones");
    }
    if (ar.sectionVersion() >= 9) {
        ar.list("zoneOverkill", h.zoneOverkill, [&](float& pile) {
            ar.value(nullptr, pile);
            ar.require(pile >= 0.0f && pile < 1.0e6f, "the save file has an impossible pile of damage");
        });
        ar.require(h.zoneOverkill.size() <= 64, "the save file has too many body zones");
    }
}

template <typename Ar>
void saveWorkPart(Ar& ar, SaveWorkSettings& w) {
    ar.list("entries", w.entries, [&](SaveWorkPriority& p) {
        ar.text("workType", p.workType);
        ar.value("priority", p.priority);
        ar.value("disabled", p.disabled);
        ar.require(p.priority <= JobSystem::kMaxPriority, "the save file has a bad work priority");
    });

}

template <typename Ar>
void saveCarryingPart(Ar& ar, Carrying& c) {
    ar.value("thing", c.thing);
}

template <typename Ar>
void saveNeedsPart(Ar& ar, Needs& n) {
    ar.value("food", n.food);
    ar.value("rest", n.rest);
    ar.value("malnutrition", n.malnutrition);
    ar.value("foodSearchAfter", n.foodSearchAfter);
    if (ar.sectionVersion() >= 2) {  // a colonist's physique (docs/design/body-builds.md)
        ar.value("fat", n.fat);
        ar.value("muscle", n.muscle);
        ar.require(n.fat >= -1.0f && n.fat <= 1.0f && n.muscle >= -1.0f && n.muscle <= 1.0f, "the save file has an impossible physique");
    }
    ar.require(n.food >= 0.0f && n.food <= 1000.0f && n.rest >= 0.0f && n.rest <= 1000.0f &&
                   n.malnutrition >= 0.0f && n.malnutrition <= 1000.0f,
               "the save file has an impossible need level");

}

template <typename Ar>
void saveSchedulePart(Ar& ar, Schedule& s) {
    std::vector<ScheduleKind> hours(s.hours.begin(), s.hours.end());
    ar.list("hours", hours, [&](ScheduleKind& kind) {
        ar.value(nullptr, kind);
        ar.require(kind <= ScheduleKind::Sleep, "the save file has a bad schedule kind");
    });
    ar.require(hours.size() == s.hours.size(), "the save file has a schedule that isn't 24 hours");
    if (hours.size() == s.hours.size()) {
        std::copy(hours.begin(), hours.end(), s.hours.begin());
    }

}

template <typename Ar>
void saveBedPart(Ar& ar, Bed& b) {
    ar.list("owners", b.owners, [&](Entity& owner) { ar.value(nullptr, owner); });

}

template <typename Ar>
void saveApparelPart(Ar& ar, SaveApparel& a) {
    ar.text("stuff", a.stuff);
    ar.value("quality", a.quality);
    ar.require(a.quality >= -1 && a.quality < 256, "the save file has an impossible quality");
    ar.value("tainted", a.tainted);
    ar.value("stripMark", a.stripMark);
    ar.value("hasOutfit", a.hasOutfit);
    ar.value("outfit", a.outfit);
    ar.value("nextCheck", a.nextCheck);
    if (ar.sectionVersion() >= 2) {
        ar.value("hasDurability", a.hasDurability);
        ar.value("durability", a.durability);
        ar.require(a.durability >= 0.0f && a.durability <= 1.0f, "the save file has an impossible durability");
    }
    if (ar.sectionVersion() >= 3) {
        ar.value("hideGear", a.hideGear);
        ar.value("hasDressing", a.hasDressing);
        ar.value("dressingItem", a.dressing.item);
        ar.value("dressingSteps", a.dressing.stepsLeft);
        ar.value("dressingInjuries", a.dressing.injuries);
        ar.value("dressingGaveUp", a.dressing.gaveUp);
    }
    if (ar.sectionVersion() >= 4) {
        ar.value("hasBlocking", a.hasBlocking);
        ar.value("blockingThreat", a.blocking.threat);
        ar.value("blockingAi", a.blocking.ai);
        ar.value("blockingHold", a.blocking.holdSteps);
        ar.value("blockingHasDir", a.blocking.hasDir);
        ar.value("blockingDirX", a.blocking.dirX);
        ar.value("blockingDirY", a.blocking.dirY);
    }
    if (ar.sectionVersion() >= 6) {
        ar.list("marks", a.marks, [&](ClothMark& m) {
            ar.value("kind", m.kind);
            ar.value("place", m.place);
            ar.value("size", m.size);
            ar.value("seed", m.seed);
            ar.require(m.kind <= ClothMarkKind::Last && m.place <= ClothPlace::Last, "the save file has a bad mark on a garment");
        });
        ar.require(a.marks.size() <= kClothMarksMost, "the save file has too many marks on a garment");
    }
}

template <typename Ar>
void saveOutfitPolicy(Ar& ar, OutfitPolicy& o) {
    ar.value("id", o.id);
    ar.text("name", o.name);
    ar.list("disallowed", o.disallowed, [&](std::string& name) { ar.text(nullptr, name); });
    ar.value("hitPointsMin", o.hitPointsMin);
    ar.value("hitPointsMax", o.hitPointsMax);
    ar.value("qualityMin", o.qualityMin);
    ar.value("qualityMax", o.qualityMax);
    if (ar.sectionVersion() >= 3) {
        ar.value("armourInBag", o.armourInBag);
        ar.value("clothesInBag", o.clothesInBag);
    }
    if (ar.sectionVersion() >= 5) {  // upgrades for quality and material (sneed 2026-12-07)
        ar.value("upgradeQuality", o.upgradeQuality);
        ar.value("upgradeMaterial", o.upgradeMaterial);
    }
    if (ar.sectionVersion() >= 7) {  // looks (sneed 2026-12-26)
        saveOutfitLook(ar, o.women);
        saveOutfitLook(ar, o.men);
    }
    ar.require(o.id != 0 && o.hitPointsMin >= 0.0f && o.hitPointsMax <= 1.0f && o.hitPointsMin <= o.hitPointsMax &&
                   o.qualityMin <= o.qualityMax,
               "the save file has an impossible outfit");
}

template <typename Ar>
void saveFuelPart(Ar& ar, Fuel& fuel) {
    ar.value("amount", fuel.amount);
    ar.value("autoRefuel", fuel.autoRefuel);
    ar.value("fillOrdered", fuel.fillOrdered);
    ar.require(fuel.amount >= 0.0f && fuel.amount <= 1.0e6f, "the save file has an impossible amount of fuel");
}

template <typename Ar>
void saveBillsPart(Ar& ar, SaveBillList& list) {
    ar.value("nextId", list.nextId);
    ar.list("bills", list.bills, [&](SaveBill& bill) {
        ar.value("id", bill.id);
        ar.text("recipe", bill.recipe);
        ar.value("mode", bill.mode);
        ar.require(bill.mode <= BillMode::Forever, "the save file has a bad bill mode");
        ar.value("count", bill.count);
        ar.require(bill.count >= 0 && bill.count <= 1000000, "the save file has an impossible bill count");
        ar.value("suspended", bill.suspended);
        if (ar.sectionVersion() >= 2) {
            ar.value("skillMin", bill.skillMin);
            ar.value("skillMax", bill.skillMax);
            ar.value("radius", bill.radius);
            ar.value("storeZone", bill.storeZone);
            if (ar.sectionVersion() >= 3) {
                ar.value("countZone", bill.countZone);
            }
            ar.value("unpauseAt", bill.unpauseAt);
            ar.value("satisfied", bill.satisfied);
            ar.list("disallowed", bill.disallowed, [&](std::string& name) { ar.text(nullptr, name); });
            ar.require(bill.skillMin >= 0 && bill.skillMax <= 20 && bill.skillMin <= bill.skillMax && bill.radius >= 0.0f &&
                           bill.unpauseAt >= 0,
                       "the save file has an impossible bill setting");
        }
        if (ar.sectionVersion() >= 4) {
            ar.value("ordered", bill.ordered);
            ar.require(bill.ordered >= 0 && bill.ordered <= 1000000, "the save file has an impossible bill count");
        }
        ar.require(bill.id != 0 && bill.id < list.nextId, "the save file has a bill with a bad id");
    });

}

template <typename Ar>
void saveSitePart(Ar& ar, SaveSite& s) {
    ar.value("stage", s.stage);
    ar.require(s.stage == ConstructionStage::Blueprint || s.stage == ConstructionStage::Frame,
               "the save file has a bad building stage");
    ar.text("stuff", s.stuff);
    ar.group("origin", [&] { saveCell(ar, s.origin); });
    ar.value("rotation", s.rotation);
    ar.require(static_cast<int>(s.rotation) <= static_cast<int>(Rot4::West), "the save file has a bad rotation");
    ar.value("sizeX", s.sizeX);
    ar.value("sizeY", s.sizeY);
    ar.require(s.sizeX >= 1 && s.sizeX <= 256 && s.sizeY >= 1 && s.sizeY <= 256,
               "the save file has a building plan of impossible size");
    ar.list("materials", s.materials, [&](SaveMaterial& m) {
        ar.text("item", m.item);
        ar.value("needed", m.needed);
        ar.value("have", m.have);
        ar.require(m.needed >= 0 && m.needed < 1000000 && m.have >= 0 && m.have < 1000000,
                   "the save file has an impossible material count");
    });
    ar.value("workTotal", s.workTotal);
    ar.value("workDone", s.workDone);
    ar.require(s.workTotal >= 0.0f && s.workTotal < 1.0e9f && s.workDone >= 0.0f && s.workDone < 1.0e9f,
               "the save file has impossible building work");
    if (ar.sectionVersion() >= 2) {  // floor plans
        ar.text("floor", s.floor);
    }

}

template <typename Ar>
void saveMoodPart(Ar& ar, Mood& m) {
    ar.value("level", m.level);
    ar.value("band", m.band);
    ar.require(m.level >= 0.0f && m.level <= 100.0f, "the save file has an impossible mood");
    ar.require(m.band <= MoodBand::Extreme, "the save file has a bad mood band");
    ar.list("memories", m.memories, [&](Memory& memory) {
        ar.text("def", memory.def);
        ar.value("expires", memory.expires);
    });

}

template <typename Ar>
void saveJoyPart(Ar& ar, SaveJoy& j) {
    ar.value("level", j.joy.level);
    ar.value("comfort", j.joy.comfort);
    ar.value("outdoors", j.joy.outdoors);
    ar.require(j.joy.level >= 0.0f && j.joy.level <= 1.0f && j.joy.comfort >= 0.0f && j.joy.comfort <= 1.0f &&
                   j.joy.outdoors >= 0.0f && j.joy.outdoors <= 1.0f,
               "the save file has an impossible need");
    ar.list("tolerance", j.joy.tolerance, [&](JoyTolerance& t) {
        ar.text("kind", t.kind);
        ar.value("amount", t.amount);
        ar.require(t.amount >= 0.0f && t.amount <= 1.0e3f, "the save file has an impossible tolerance");
        if (ar.sectionVersion() >= 2) {
            ar.value("bored", t.bored);
        }
    });
    ar.text("activity", j.activity);
}

template <typename Ar>
void savePosturePart(Ar& ar, Posture& p) {
    ar.value("stance", p.stance);
    ar.value("facingX", p.facingX);
    ar.value("facingY", p.facingY);
    ar.require(static_cast<int>(p.stance) <= static_cast<int>(Stance::Prone), "the save file has a bad stance");

}

template <typename Ar>
void saveAnimalPart(Ar& ar, Animal& a) {
    ar.value("started", a.started);
    ar.value("wild", a.wild);
    ar.value("feeding", a.feeding);
    ar.value("sleepShift", a.sleepShift);
    ar.value("herd", a.herd);
    ar.value("bornAt", a.bornAt);
    ar.value("diedAt", a.diedAt);
    ar.value("food", a.food);
    ar.value("foodAt", a.foodAt);
    ar.value("mode", a.mode);
    ar.value("until", a.until);
    ar.value("nextThink", a.nextThink);
    ar.value("staysUntil", a.staysUntil);
    ar.group("goal", [&] { saveCell(ar, a.goal); });
    if (ar.sectionVersion() >= 2) {  // N5: fights
        ar.value("temper", a.temper);
        ar.value("enemy", a.enemy);
        ar.value("temperUntil", a.temperUntil);
        ar.value("huntAfter", a.huntAfter);
        ar.require(static_cast<int>(a.temper) <= static_cast<int>(AnimalTemper::Manhunter), "the save file has a bad animal temper");
    }
    if (ar.sectionVersion() >= 3) {  // burrowers (monsters.md)
        ar.value("burrow", a.burrow);
        ar.value("burrowSteps", a.burrowSteps);
        ar.value("burrowX", a.burrowX);
        ar.value("burrowY", a.burrowY);
        ar.value("burrowAfter", a.burrowAfter);
        ar.require(static_cast<int>(a.burrow) <= static_cast<int>(BurrowPhase::Emerge), "the save file has a bad burrow phase");
    }
    if (ar.sectionVersion() >= 4) {  // animal ways (animal-ways.md)
        ar.value("drinkAt", a.drinkAt);
        ar.value("alertAfter", a.alertAfter);
        ar.value("fleeX", a.fleeX);
        ar.value("fleeY", a.fleeY);
        ar.value("fleeLegs", a.fleeLegs);
        ar.value("bodyShare", a.bodyShare);
        ar.require(a.bodyShare > 0.0f && a.bodyShare <= 100.0f, "the save file has a bad share of hit points for an animal");
    }
    if (ar.sectionVersion() >= 5) {  // wildlife (wildlife.md)
        ar.value("trek", a.trek);
        ar.group("trekTo", [&] { saveCell(ar, a.trekTo); });
        ar.value("trekUntil", a.trekUntil);
        ar.value("raider", a.raider);
        ar.value("eaten", a.eaten);
        ar.require(static_cast<int>(a.trek) <= static_cast<int>(TrekWhy::Prey), "the save file has a bad reason for an animal's long walk");
    }
    ar.require(static_cast<int>(a.mode) <= static_cast<int>(AnimalMode::Trek), "the save file has a bad animal mode");
    ar.require(a.sleepShift < 24, "the save file has a bad animal sleep shift");
}

template <typename Ar>
void saveCarePart(Ar& ar, AnimalCare& c) {
    ar.value("markTame", c.markTame);
    ar.value("markSlaughter", c.markSlaughter);
    if (ar.sectionVersion() >= 2) {  // N2: hunting
        ar.value("markHunt", c.markHunt);
        ar.value("collect", c.collect);
    }
    if (ar.sectionVersion() >= 3) {  // animal names
        ar.text("name", c.name);
    }
    ar.value("zone", c.zone);
    ar.value("hasHome", c.hasHome);
    ar.group("home", [&] { saveCell(ar, c.home); });
    ar.value("tamedAt", c.tamedAt);
    ar.value("heldUntil", c.heldUntil);
    ar.value("starvingSince", c.starvingSince);
    ar.value("nextTrainAt", c.nextTrainAt);
    ar.value("lastTrainAt", c.lastTrainAt);
    ar.value("noPathUntil", c.noPathUntil);
    for (int t = 0; t < kTrainableCount; ++t) {
        ar.group(trainableName(static_cast<Trainable>(t)), [&] {
            ar.value("steps", c.training[t].steps);
            ar.value("wanted", c.training[t].wanted);
        });
    }
    ar.value("pathSlot", c.path.slot);
    ar.value("pathSerial", c.path.serial);
    ar.group("pathGoal", [&] { saveCell(ar, c.pathGoal); });
    ar.value("pathMode", c.pathMode);
    ar.require(static_cast<int>(c.pathMode) <= static_cast<int>(AnimalMode::EatItem), "the save file has a bad animal path mode");
    if (ar.sectionVersion() >= 4) {  // animal beds
        ar.value("bed", c.bed);
    }
    if (ar.sectionVersion() >= 5) {  // animals won over meal by meal
        ar.value("meals", c.meals);
        ar.require(c.meals >= 0, "the save file has a bad number of meals for an animal");
    }
}

template <typename Ar>
void saveBreedPart(Ar& ar, AnimalBreed& b) {
    ar.value("pregnantUntil", b.pregnantUntil);
    ar.value("litter", b.litter);
    ar.value("fertilized", b.fertilized);
    ar.value("nextMateAt", b.nextMateAt);
    ar.value("milkSince", b.milkSince);
    ar.value("woolSince", b.woolSince);
    ar.value("eggSince", b.eggSince);
    ar.value("courting", b.courting);
    ar.value("courtUntil", b.courtUntil);
    if (ar.sectionVersion() >= 2) {
        ar.value("breedingOff", b.breedingOff);
    }
}

template <typename Ar>
void saveYoungPart(Ar& ar, Young& y) {
    ar.value("mother", y.mother);
}

template <typename Ar>
void saveHatchingPart(Ar& ar, Hatching& h) {
    ar.value("hatchAt", h.hatchAt);
}

template <typename Ar>
void saveGearPart(Ar& ar, Gear& g) {
    ar.value("weapon", g.weapon);
    ar.list("apparel", g.apparel, [&](Entity& a) { ar.value(nullptr, a); });

}

template <typename Ar>
void saveEquippedByPart(Ar& ar, EquippedBy& b) {
    ar.value("pawn", b.pawn);
}

template <typename Ar>
void saveDrawnAim(Ar& ar, DrawnAim& d) {
    ar.value("drawnPawn", d.pawn);
    ar.value("drawnPart", d.part);
    ar.value("drawnDx", d.dx);
    ar.value("drawnDy", d.dy);
    ar.value("drawnUp", d.up);
    ar.require(std::isfinite(d.dx) && std::isfinite(d.dy) && std::isfinite(d.up), "the save file has a bad aim");
}

template <typename Ar>
void saveShooterPart(Ar& ar, Shooter& sh) {
    ar.value("phase", sh.phase);
    ar.require(static_cast<int>(sh.phase) <= static_cast<int>(ar.version() >= 17 ? ShotPhase::Reloading : ShotPhase::Cooling),
               "the save file has a bad trigger phase");
    ar.value("stepsLeft", sh.stepsLeft);
    ar.value("shotsLeft", sh.shotsLeft);
    ar.value("target", sh.target);
    ar.value("aimX", sh.aimX);
    ar.value("aimY", sh.aimY);
    ar.value("aimZ", sh.aimZ);
    ar.value("player", sh.player);
    ar.value("recoil", sh.recoil);
    if (ar.sectionVersion() >= 5) {  // sneed's cooldown bursts
        ar.value("stored", sh.stored);
        ar.value("refill", sh.refill);
        ar.value("refillFrom", sh.refillFrom);
        ar.value("storeGun", sh.storeGun);
    }
    if (ar.sectionVersion() >= 6) {  // the crosshair on a drawn body
        saveDrawnAim(ar, sh.drawn);
    }
    if (ar.sectionVersion() >= 8) {  // thrown weapons (the pila)
        ar.value("throwStage", sh.throwStage);
        ar.require(sh.throwStage <= 3, "the save file has a bad throw");
    }
    if (ar.sectionVersion() >= 9) {  // real magazines
        ar.value("reloadFrom", sh.reloadFrom);
        ar.value("reloadHad", sh.reloadHad);
        ar.require(sh.reloadFrom >= 0 && sh.reloadHad >= 0, "the save file has a bad reload");
    } else if (sh.phase == ShotPhase::Reloading) {
        sh.reloadFrom = sh.stepsLeft;
    }
}

template <typename Ar>
void saveKickPart(Ar& ar, RecoilKick& k) {
    ar.value("up", k.up);
    ar.value("side", k.side);
    ar.value("shots", k.shots);
    ar.value("sinceShot", k.sinceShot);
    ar.require(std::isfinite(k.up) && std::isfinite(k.side) && k.shots >= 0 && k.sinceShot >= 0,
               "the save file has a bad gun kick");
}

template <typename Ar>
void saveStowedPart(Ar& ar, std::vector<Entity>& items) {
    ar.list("items", items, [&](Entity& item) { ar.value(nullptr, item); });
}

template <typename Ar>
void saveWeaponSwitchPart(Ar& ar, WeaponSwitch& w) {
    ar.value("to", w.to);
    ar.value("stepsLeft", w.stepsLeft);
    ar.require(w.stepsLeft >= 0 && (w.stepsLeft == 0 || w.to != kNoEntity), "the save file has a bad weapon switch");
}

template <typename Ar>
void saveRollPart(Ar& ar, DodgeRoll& r) {
    ar.value("phase", r.phase);
    ar.require(static_cast<int>(r.phase) <= static_cast<int>(RollPhase::Recovery), "the save file has a bad dodge roll phase");
    ar.value("stepsLeft", r.stepsLeft);
    ar.value("rolled", r.rolled);
    ar.value("dirX", r.dirX);
    ar.value("dirY", r.dirY);
    ar.value("cooldown", r.cooldown);
    ar.value("proof", r.proof);
    ar.require(r.stepsLeft >= 0 && r.rolled >= 0 && r.cooldown >= 0 && std::isfinite(r.dirX) && std::isfinite(r.dirY),
               "the save file has a bad dodge roll");
}

template <typename Ar>
void saveTraversePart(Ar& ar, Traverse& t) {
    ar.value("kind", t.kind);
    ar.value("landing", t.landing);
    ar.require(static_cast<int>(t.kind) <= static_cast<int>(TraverseKind::Leap) && t.kind != TraverseKind::None &&
                   static_cast<int>(t.landing) <= static_cast<int>(LandingKind::Hard),
               "the save file has a bad parkour move");
    ar.value("x0", t.x0);
    ar.value("y0", t.y0);
    ar.value("z0", t.z0);
    ar.value("x1", t.x1);
    ar.value("y1", t.y1);
    ar.value("z1", t.z1);
    ar.value("level1", t.level1);
    ar.value("perchAtEnd", t.perchAtEnd);
    ar.value("edge", t.edge);
    ar.value("edgeFar", t.edgeFar);
    ar.value("topZ", t.topZ);
    ar.value("speed", t.speed);
    ar.value("steps", t.steps);
    ar.value("done", t.done);
    ar.value("catchSteps", t.catchSteps);
    ar.value("loopSteps", t.loopSteps);
    ar.value("staminaPerStep", t.staminaPerStep);
    ar.value("started", t.started);
    ar.value("hang", t.hang);
    ar.value("zNow", t.zNow);
    if (ar.sectionVersion() >= 2) {
        ar.value("side", t.side);
        ar.value("runUp", t.runUp);
        ar.value("bumped", t.bumped);
        ar.value("fx", t.fx);
        ar.value("fy", t.fy);
        ar.value("freeHang", t.freeHang);
    }
    ar.require(t.steps > 0 && t.done >= 0 && t.done <= t.steps && t.catchSteps >= 0 && t.loopSteps >= 0 && t.level1 >= 0 &&
                   t.level1 < Map::kAllLevels && std::isfinite(t.x1) && std::isfinite(t.y1) && std::isfinite(t.z1),
               "the save file has a bad parkour move");
}

template <typename Ar>
void saveMotionPart(Ar& ar, SaveMotion& sm) {
    BodyMotion& m = sm.m;
    ar.text("clip", sm.clip);
    ar.value("time", m.time);
    ar.value("rate", m.rate);
    ar.value("faceX", m.faceX);
    ar.value("faceY", m.faceY);
    ar.value("scale", m.scale);
    ar.value("doneF", m.doneF);
    ar.value("doneR", m.doneR);
    ar.value("doneYaw", m.doneYaw);
    ar.value("pushMetres", m.pushMetres);
    ar.value("pushSteps", m.pushSteps);
    ar.value("pushFrom", m.pushFrom);
    ar.value("pushTo", m.pushTo);
    ar.value("turnBody", m.turnBody);
    ar.value("lost", m.lost);
    if (ar.sectionVersion() >= 2) {  // upper-body clips and the player's free feet (2026-11-18)
        ar.value("upper", m.upper);
        ar.value("freeFeet", m.freeFeet);
    }
    if (ar.sectionVersion() >= 3) {  // a blow at a body on the ground steps to its place beside it (2026-11-30)
        ar.value("pushRight", m.pushRight);
        ar.value("upperWhileShift", m.upperWhileShift);
    }
    // (Rate 0: a charged blow held drawn back, or a body on a blade.)
    ar.require(std::isfinite(m.pushRight) && std::isfinite(m.time) && std::isfinite(m.rate) && m.rate >= 0.0f && std::isfinite(m.faceX) && std::isfinite(m.faceY) &&
                   std::isfinite(m.scale) && std::isfinite(m.doneF) && std::isfinite(m.doneR) && std::isfinite(m.doneYaw) &&
                   std::isfinite(m.pushMetres) && m.pushSteps >= 0 && m.pushFrom >= 0 && m.pushTo >= m.pushFrom && std::isfinite(m.lost),
               "the save file has a bad body motion");
}

template <typename Ar>
void saveProjectilePart(Ar& ar, SaveProjectile& sp) {
    ar.text("def", sp.def);
    ar.text("weapon", sp.weapon);
    ar.value("launcher", sp.p.launcher);
    ar.value("x", sp.p.x);
    ar.value("y", sp.p.y);
    ar.value("z", sp.p.z);
    ar.value("vx", sp.p.vx);
    ar.value("vy", sp.p.vy);
    ar.value("vz", sp.p.vz);
    ar.value("level", sp.p.level);
    ar.value("age", sp.p.age);
    ar.group("startCell", [&] { saveCell(ar, sp.p.startCell); });
    ar.value("seed", sp.p.seed);
    if (ar.sectionVersion() >= 2) {
        ar.value("damageFactor", sp.p.damageFactor);
    }
    if (ar.sectionVersion() >= 6) {
        saveDrawnAim(ar, sp.p.drawn);
    }
    if (ar.sectionVersion() >= 7) {  // buckshot pellets and bouncing shells
        ar.value("damageScale", sp.p.damageScale);
        ar.value("sinceBounce", sp.p.sinceBounce);
    }
}

template <typename Ar>
void saveGrenadePart(Ar& ar, SaveGrenade& sg) {
    ar.text("def", sg.def);
    ar.text("item", sg.item);
    ar.value("thrower", sg.g.thrower);
    ar.value("x", sg.g.x);
    ar.value("y", sg.g.y);
    ar.value("z", sg.g.z);
    ar.value("vx", sg.g.vx);
    ar.value("vy", sg.g.vy);
    ar.value("vz", sg.g.vz);
    ar.value("level", sg.g.level);
    ar.value("age", sg.g.age);
    ar.value("fuse", sg.g.fuse);
    ar.group("startCell", [&] { saveCell(ar, sg.g.startCell); });
    ar.value("seed", sg.g.seed);
    if (ar.sectionVersion() >= 2) {  // bouncing grenades
        ar.value("sinceBounce", sg.g.sinceBounce);
    }
}

template <typename Ar>
void saveBeltPart(Ar& ar, SaveBelt& belt) {
    ar.list("stacks", belt.stacks, [&](SaveBeltStack& s) {
        ar.text("item", s.item);
        ar.value("count", s.count);
        ar.require(s.count > 0, "the save file has an empty stack of grenades on a belt");
    });
}

template <typename Ar>
void saveThrowerPart(Ar& ar, SaveThrower& st) {
    ar.value("phase", st.t.phase);
    ar.require(static_cast<int>(st.t.phase) <= static_cast<int>(ThrowPhase::Cooling), "the save file has a bad throwing phase");
    ar.value("stepsLeft", st.t.stepsLeft);
    ar.text("item", st.item);
    ar.value("target", st.t.target);
    ar.value("aimX", st.t.aimX);
    ar.value("aimY", st.t.aimY);
    ar.value("player", st.t.player);
}

template <typename Ar>
void saveAttunementPart(Ar& ar, SaveAttunement& a) {
    ar.value("level", a.level);
    ar.require(a.level >= 1 && a.level <= 99, "the save file has a bad attunement level");
    ar.value("strain", a.strain);
    ar.value("focus", a.focus);
    ar.require(a.strain >= 0.0f && a.strain < 1e6f && a.focus >= 0.0f && a.focus <= 1.0f, "the save file has impossible strain or focus");
    ar.list("powers", a.powers, [&](std::string& name) { ar.text(nullptr, name); });
}

template <typename Ar>
void saveCastingPart(Ar& ar, SaveCasting& s) {
    ar.text("power", s.power);
    ar.value("target", s.c.target);
    ar.group("cell", [&] { saveCell(ar, s.c.cell); });
    ar.value("stepsLeft", s.c.stepsLeft);
    ar.value("player", s.c.player);
}

template <typename Ar>
void saveResonanceFxPart(Ar& ar, ResonanceEffects& fx) {
    ar.value("numbSteps", fx.numbSteps);
    ar.value("painFactor", fx.painFactor);
    ar.value("burdenSteps", fx.burdenSteps);
    ar.value("movingMax", fx.movingMax);
    if (ar.sectionVersion() >= 2) {
        ar.value("frenzySteps", fx.frenzySteps);
    }
    ar.require(fx.numbSteps >= 0 && fx.burdenSteps >= 0 && fx.frenzySteps >= 0, "the save file has a resonance effect with negative time");
}

template <typename Ar>
void saveKnockedPart(Ar& ar, KnockedDown& k) {
    ar.value("stepsLeft", k.stepsLeft);
    ar.value("before", k.before);
    ar.require(static_cast<int>(k.before) <= static_cast<int>(Stance::Prone), "the save file has a bad stance");
    if (ar.sectionVersion() >= 3) {  // getting up after a knockdown (sneed 2026-11-27)
        ar.value("gettingUp", k.gettingUp);
        ar.value("side", k.side);
        ar.require(k.side >= -1 && k.side < 4, "the save file has a bad knockdown side");
    }
}

template <typename Ar>
void saveDoorPart(Ar& ar, Door& d) {
    ar.value("progress", d.progress);
    ar.value("hold", d.hold);
    ar.value("open", d.open);
    if (ar.sectionVersion() >= 2) {  // told to stay open or shut (sneed 2026-12-25)
        ar.value("order", d.order);
        ar.require(static_cast<int>(d.order) <= static_cast<int>(DoorOrder::StayShut), "the save file has a bad door order");
    }
}

template <typename Ar>
void savePowerPart(Ar& ar, PowerPart& part) {
    ar.value("on", part.on);
    ar.value("powered", part.powered);
    ar.value("stored", part.stored);
    ar.require(part.stored >= 0.0 && part.stored < 1e9, "the save file has a battery with impossible charge");
    ar.value("draw", part.draw);
    ar.require(part.draw == part.draw && part.draw < 1e9, "the save file has an impossible power draw");
}

template <typename Ar>
void saveFactionPart(Ar& ar, Faction& f) {
    ar.value("id", f.id);
    ar.require(f.id != 0, "the save file has faction 0");

}

template <typename Ar>
void saveFighterPart(Ar& ar, Fighter& f) {
    ar.value("drafted", f.drafted);
    ar.value("advances", f.advances);
    ar.group("anchor", [&] { saveCell(ar, f.anchor); });
    ar.value("leash", f.leash);
    ar.value("moveOrdered", f.moveOrdered);
    ar.value("forcedTarget", f.forcedTarget);
    ar.value("target", f.target);
    ar.value("hasSpot", f.hasSpot);
    ar.group("spot", [&] { saveCell(ar, f.spot); });
    ar.group("fireCell", [&] { saveCell(ar, f.fireCell); });
    ar.value("fireStance", f.fireStance);
    ar.require(static_cast<int>(f.fireStance) <= static_cast<int>(Stance::Prone), "the save file has a bad stance");
    ar.value("canFire", f.canFire);
    ar.value("fallingBack", f.fallingBack);
    ar.value("nextPlan", f.nextPlan);
    ar.value("walk", f.walk);
    ar.value("repaths", f.repaths);
    ar.value("pathSlot", f.path.slot);
    ar.value("pathSerial", f.path.serial);
    ar.list("known", f.known, [&](KnownEnemy& k) {
        ar.value("pawn", k.pawn);
        ar.value("x", k.x);
        ar.value("y", k.y);
        ar.value("level", k.level);
        ar.value("seenAt", k.seenAt);
        if (ar.sectionVersion() >= 5) {
            ar.value("firsthand", k.firsthand);
        }
    });
    if (ar.version() >= 17) {
        ar.value("reactUntil", f.reactUntil);
        ar.value("dodgeUntil", f.dodgeUntil);
    }
    if (ar.sectionVersion() >= 2) {  // F6: what the alarm or a raid has it do
        ar.value("mode", f.mode);
        ar.require(static_cast<int>(f.mode) <= static_cast<int>(FightMode::Rescue), "the save file has a bad fighter mode");
        ar.value("defending", f.defending);
        ar.value("squad", f.squad);
        ar.value("hasGoal", f.hasGoal);
        ar.group("goal", [&] { saveCell(ar, f.goal); });
        ar.value("retreat", f.retreat);
    }
    if (ar.sectionVersion() >= 3) {  // F10: carrying a downed friend to cover
        ar.value("rescuing", f.rescuing);
        ar.value("lifted", f.lifted);
        ar.group("rescueTo", [&] { saveCell(ar, f.rescueTo); });
    }
    if (ar.sectionVersion() >= 4) {  // a Wimp falling back after a hit
        ar.value("cowerUntil", f.cowerUntil);
    }
    if (ar.sectionVersion() >= 5) {  // stealth (docs/design/stealth.md); older saves: alerted, as a fighter was
        ar.value("alert", f.alert);
        ar.require(static_cast<int>(f.alert) <= static_cast<int>(Alert::Alerted), "the save file has a bad alert state");
        ar.value("onGuard", f.onGuard);
        ar.value("called", f.called);
        ar.value("alertAt", f.alertAt);
        ar.value("hasSuspect", f.hasSuspect);
        ar.value("suspectX", f.suspectX);
        ar.value("suspectY", f.suspectY);
        ar.value("suspect", f.suspect);
        ar.value("suspectAt", f.suspectAt);
    }
    if (ar.sectionVersion() >= 9) {  // drafted orders (sneed 2026-12-05): a building to attack, a job of the player's
        ar.value("forcedBuilding", f.forcedBuilding);
        ar.value("onJob", f.onJob);
    }
    if (ar.sectionVersion() >= 10) {  // running from an animal after a failed taming (sneed 2026-12-15)
        ar.value("panicUntil", f.panicUntil);
    }
    if (ar.sectionVersion() >= 6) {  // team play (docs/design/team-play.md)
        ar.value("role", f.role);
        ar.require(static_cast<int>(f.role) <= static_cast<int>(TeamRole::FallBack), "the save file has a bad team role");
        ar.value("roleSince", f.roleSince);
        ar.value("flankSide", f.flankSide);
        ar.value("lastCall", f.lastCall);
        ar.require(static_cast<int>(f.lastCall) <= static_cast<int>(Callout::EnemyDown), "the save file has a bad call-out");
        ar.value("calloutAt", f.calloutAt);
        ar.value("alliesDown", f.alliesDown);
        ar.value("allyDownAt", f.allyDownAt);
        ar.value("suppressedUntil", f.suppressedUntil);
    }

}

template <typename Ar>
void saveMeleePart(Ar& ar, Melee& m) {
    ar.value("phase", m.phase);
    ar.require(m.phase <= MeleePhase::Recovery, "the save file has a bad melee phase");
    ar.value("stepsLeft", m.stepsLeft);
    ar.value("target", m.target);
    ar.value("tool", m.tool);
    ar.value("weaponTool", m.weaponTool);
    ar.value("player", m.player);
    ar.value("committed", m.committed);
    ar.value("aimX", m.aimX);
    ar.value("aimY", m.aimY);
    ar.value("aimZ", m.aimZ);
    ar.value("seed", m.seed);
    ar.value("threat", m.threat);
    ar.value("defense", m.defense);
    ar.require(m.defense <= MeleeDefense::Backstep, "the save file has a bad melee defense");
    ar.value("reactAt", m.reactAt);
    ar.value("blockFrom", m.blockFrom);
    ar.value("blockUntil", m.blockUntil);
    ar.value("dodged", m.dodged);
    if (ar.sectionVersion() >= 2) {  // real-time combat: guard and breath
        ar.value("guardCount", m.guardCount);
        ar.value("guardFrom", m.guardFrom);
        ar.value("guardBrokenUntil", m.guardBrokenUntil);
        ar.value("noDefendUntil", m.noDefendUntil);
    }
    if (ar.sectionVersion() >= 3) {  // real-time combat phase 2: waiting out a raised guard
        ar.value("guardWaitFrom", m.guardWaitFrom);
        ar.value("nextRollAt", m.nextRollAt);
    }
    if (ar.sectionVersion() >= 4) {  // focus, footwork and the fight response (docs/design/focus.md)
        ar.value("focus", m.focus);
        ar.value("focusPlayer", m.focusPlayer);
        ar.value("low", m.low);
        ar.value("circleDir", m.circleDir);
        ar.value("nextFootworkAt", m.nextFootworkAt);
        ar.value("footworkUntil", m.footworkUntil);
        ar.value("engagedAt", m.engagedAt);
        ar.value("response", m.response);
        ar.require(m.response <= FightResponse::Ignore, "the save file has a bad fight response");
        ar.require(m.circleDir == 1 || m.circleDir == -1, "the save file has a bad footwork direction");
    }
    if (ar.sectionVersion() >= 5) {  // lock-on, Elden Ring style (docs/design/lock-on.md)
        ar.value("focusSeenAt", m.focusSeenAt);
    }
    if (ar.sectionVersion() >= 6) {  // Tab's round (sneed 2026-11-19)
        ar.list("focusTried", m.focusTried, [&](Entity& e) { ar.value(nullptr, e); });
        ar.value("focusTriedAt", m.focusTriedAt);
    }
    if (ar.sectionVersion() >= 7) {  // finishers (sneed 2026-11-20)
        ar.value("finisher", m.finisher);
        ar.value("finisherFrom", m.finisherFrom);
        ar.value("finisherSteps", m.finisherSteps);
    }
    if (ar.sectionVersion() >= 8) {  // Elden Ring style attacks (souls-combat.md)
        ar.value("kind", m.kind);
        ar.require(m.kind < SoulsAttack::Count || m.kind == SoulsAttack::None, "the save file has a bad attack kind");
        ar.value("combo", m.combo);
        ar.value("windupSteps", m.windupSteps);
        ar.value("recoverySteps", m.recoverySteps);
        ar.value("endedAt", m.endedAt);
        ar.value("buffered", m.buffered);
        ar.require(m.buffered < SoulsAttack::Count || m.buffered == SoulsAttack::None, "the save file has a bad attack kind");
        ar.value("bufferedTarget", m.bufferedTarget);
        ar.value("bufferedHold", m.bufferedHold);
        ar.value("holding", m.holding);
        ar.value("chargeSteps", m.chargeSteps);
        ar.value("chargeRate", m.chargeRate);
        ar.value("aiChargeFor", m.aiChargeFor);
        ar.value("aiChain", m.aiChain);
        ar.value("stunUntil", m.stunUntil);
        ar.value("counterUntil", m.counterUntil);
        ar.value("guardStun", m.guardStun);
        ar.value("rollEndsAt", m.rollEndsAt);
    }
    if (ar.sectionVersion() >= 9) {  // the opening after a chain (sneed 2026-11-28)
        ar.value("openUntil", m.openUntil);
    }
    if (ar.sectionVersion() >= 10) {  // blocked-hit delay, too-early presses, riposte reel (sneed 2026-11-28)
        ar.value("attackAfter", m.attackAfter);
        ar.value("mistimed", m.mistimed);
        ar.value("critImmuneUntil", m.critImmuneUntil);
        ar.value("impaleStaggerAt", m.impaleStaggerAt);
        ar.value("impaleFromX", m.impaleFromX);
        ar.value("impaleFromY", m.impaleFromY);
        ar.value("impaleResumeAt", m.impaleResumeAt);
        ar.value("impaleRate", m.impaleRate);
    }
    if (ar.sectionVersion() >= 11) {  // the running lunge's carry (sneed 2026-11-28)
        ar.value("lungeSpeed", m.lungeSpeed);
    }
    if (ar.sectionVersion() >= 12) {  // footwork into a blow, push-back and the thrust (sneed 2026-11-29)
        ar.value("advanceLeft", m.advanceLeft);
        ar.value("advanceSteps", m.advanceSteps);
        ar.value("startX", m.startX);
        ar.value("startY", m.startY);
        ar.value("thrustReadyAt", m.thrustReadyAt);
        ar.value("shoveX", m.shoveX);
        ar.value("shoveY", m.shoveY);
        ar.value("shoveLeft", m.shoveLeft);
        ar.value("shoveSteps", m.shoveSteps);
    }
    if (ar.sectionVersion() >= 13) {  // light strings (sneed 2026-12-01)
        ar.value("lightCombo", m.lightCombo);
        ar.value("lightAt", m.lightAt);
    }
    if (ar.sectionVersion() >= 14) {  // melee skill tiers' dodge quota (sneed 2026-12-04)
        ar.value("dodgeWindowFrom", m.dodgeWindowFrom);
        ar.value("dodgesInWindow", m.dodgesInWindow);
    }
    if (ar.sectionVersion() >= 15) {  // dual wielding's off-hand blow (sneed 2026-12-08)
        ar.value("offhandBlow", m.offhandBlow);
    }
    if (ar.sectionVersion() >= 16) {  // a swing where the player clicked (sneed 2026-12-27)
        ar.value("turnX", m.turnX);
        ar.value("turnY", m.turnY);
        ar.value("bufferedTurnX", m.bufferedTurnX);
        ar.value("bufferedTurnY", m.bufferedTurnY);
        ar.value("leadUsed", m.leadUsed);
    }
    if (ar.sectionVersion() >= 17) {  // the timed parry (sneed 2026-12-29)
        ar.value("parryFrom", m.parry.from);
        ar.value("parryUntil", m.parry.until);
        ar.value("parryAgain", m.parry.again);
        ar.value("parryPlanAt", m.parry.planAt);
        ar.value("parryPlanFor", m.parry.planFor);
        ar.value("parryMetAt", m.parry.metAt);
        ar.value("parryMetWho", m.parry.metWho);
        ar.value("parryMetPart", m.parry.metPart);
    }
}

template <typename Ar>
void saveSocialPart(Ar& ar, Social& social, bool withLovin, bool withLibido = false, bool withAsk = false) {
    ar.value("nextTalk", social.nextTalk);
    if (withLovin) {  // social section 2: lovin
        ar.value("nextLovin", social.nextLovin);
    }
    if (withLibido) {  // social section 4: libido (sneed 2026-12-04)
        ar.value("libido", social.libido);
        ar.value("lastLovin", social.lastLovin);
        ar.value("lastManLovin", social.lastManLovin);
        ar.require(social.libido >= 0.0f && social.libido <= 1.0f, "the save file has an impossible libido");
    }
    if (withAsk) {  // social section 5: concubines
        ar.value("nextAsk", social.nextAsk);
    }
    ar.value("mourned", social.mourned);
    ar.list("memories", social.memories, [&](OpinionMemory& m) {
        ar.value("other", m.other);
        ar.text("label", m.label);
        ar.value("offset", m.offset);
        ar.value("expires", m.expires);
        ar.require(m.offset >= -1.0e3f && m.offset <= 1.0e3f, "the save file has an impossible opinion");
    });
    ar.list("bonds", social.bonds, [&](Bond& b) {
        ar.value("kind", b.kind);
        ar.require(static_cast<int>(b.kind) < kBondKinds, "the save file has a bad bond kind");
        ar.value("other", b.other);
        ar.value("since", b.since);
    });
}

template <typename Ar>
void saveTalkingPart(Ar& ar, SaveTalking& st) {
    ar.text("def", st.def);
    ar.value("with", st.t.with);
    ar.value("until", st.t.until);
    ar.value("started", st.t.started);
    ar.value("ok", st.t.ok);
}

template <typename Ar>
void savePouncePart(Ar& ar, Pounce& p) {
    ar.value("stepsLeft", p.stepsLeft);
    ar.value("readyAt", p.readyAt);
    ar.value("dirX", p.dirX);
    ar.value("dirY", p.dirY);
    ar.value("perStep", p.perStep);
    ar.require(p.stepsLeft >= 0 && p.stepsLeft < 100000 && p.perStep >= 0.0f && p.perStep < 10.0f, "the save file has an impossible pounce");
}

template <typename Ar>
void saveHunterPart(Ar& ar, Hunter& p) {
    int phase = static_cast<int>(p.phase);
    ar.value("phase", phase);
    ar.require(phase >= 0 && phase <= static_cast<int>(HuntPhase::Away), "the save file has an unknown part of a hunt");
    p.phase = static_cast<HuntPhase>(phase);
    ar.value("prey", p.prey);
    ar.value("hasLair", p.hasLair);
    ar.group("lair", [&] { saveCell(ar, p.lair); });
    ar.value("until", p.until);
    ar.value("aloneSince", p.aloneSince);
    ar.value("wholeAtStrike", p.wholeAtStrike);
    ar.value("breaks", p.breaks);
    ar.value("fromX", p.fromX);
    ar.value("fromY", p.fromY);
}

template <typename Ar>
void saveSuicidePart(Ar& ar, Suicide& s) {
    ar.value("fuseAt", s.fuseAt);
    ar.value("fired", s.fired);
}

template <typename Ar>
void saveStaggeredPart(Ar& ar, Staggered& s) {
    ar.value("stepsLeft", s.stepsLeft);
    ar.require(s.stepsLeft >= 0 && s.stepsLeft < 100000, "the save file has an impossible stagger");
}

template <typename Ar>
void savePuntedPart(Ar& ar, BlastPunted& p) {
    ar.value("stepsLeft", p.stepsLeft);
    ar.require(p.stepsLeft >= 0 && p.stepsLeft < 100000, "the save file has an impossible rest after a blast");
}

template <typename Ar>
void savePoisePart(Ar& ar, Poise& p) {
    ar.value("immuneLeft", p.immuneLeft);
    ar.value("staggerWait", p.staggerWait);
    ar.require(p.immuneLeft >= 0 && p.immuneLeft < 1000000 && p.staggerWait >= 0 && p.staggerWait < 1000000,
               "the save file has an impossible poise");
}

template <typename Ar>
void saveSocialFightPart(Ar& ar, SocialFight& f) {
    ar.value("opponent", f.opponent);
    ar.value("startedAt", f.startedAt);
    ar.value("endsBy", f.endsBy);
    ar.value("nextMove", f.nextMove);
}

template <typename Ar>
void saveLovinPart(Ar& ar, Lovin& l) {
    ar.value("partner", l.partner);
    ar.value("startedAt", l.startedAt);
    ar.value("until", l.until);
    ar.value("pose", l.pose);
    ar.require(l.pose <= LovinPose::Alone, "the save file has a bad lovin pose");
}

template <typename Ar>
void saveKissDatePart(Ar& ar, KissDate& k) {
    ar.value("other", k.other);
    ar.value("until", k.until);
    ar.value("kissing", k.kissing);
    ar.value("walker", k.walker);
}

template <typename Ar>
void saveTurretPart(Ar& ar, Turret& t) {
    ar.value("phase", t.phase);
    ar.require(static_cast<int>(t.phase) <= static_cast<int>(TurretPhase::Cooling), "the save file has a bad turret phase");
    ar.value("stepsLeft", t.stepsLeft);
    ar.value("shotsLeft", t.shotsLeft);
    ar.value("target", t.target);
    if (ar.sectionVersion() >= 2) {
        ar.value("fuse", t.fuse);
        ar.value("fuseRolled", t.fuseRolled);
    }
}

template <typename Ar>
void saveArtilleryPart(Ar& ar, Artillery& a) {
    ar.value("phase", a.phase);
    ar.require(static_cast<int>(a.phase) <= static_cast<int>(TurretPhase::Cooling), "the save file has a bad artillery phase");
    ar.value("stepsLeft", a.stepsLeft);
    ar.value("shotsLeft", a.shotsLeft);
    ar.value("crew", a.crew);
    ar.value("holdFire", a.holdFire);
    ar.value("hasAim", a.hasAim);
    ar.value("aimX", a.aimX);
    ar.value("aimY", a.aimY);
    ar.value("aimPawn", a.aimPawn);
    ar.value("target", a.target);
    ar.value("volleyX", a.volleyX);
    ar.value("volleyY", a.volleyY);
    ar.list("hitCells", a.hitCells, [&](CellPos& c) { saveCell(ar, c); });
}

template <typename Ar>
void saveShellPart(Ar& ar, SaveShell& ss) {
    ar.text("def", ss.def);
    ar.text("gun", ss.gun);
    ar.value("launcher", ss.s.launcher);
    ar.value("fromX", ss.s.fromX);
    ar.value("fromY", ss.s.fromY);
    ar.value("fromZ", ss.s.fromZ);
    ar.value("toX", ss.s.toX);
    ar.value("toY", ss.s.toY);
    ar.value("level", ss.s.level);
    ar.value("steps", ss.s.steps);
    ar.value("age", ss.s.age);
    ar.value("seed", ss.s.seed);
    ar.require(ss.s.steps >= 1 && ss.s.age >= 0, "the save file has a bad shell flight");
}

template <typename Ar>
void saveTrapPart(Ar& ar, Trap& t) {
    ar.value("sprung", t.sprung);
    ar.list("known", t.known, [&](FactionId& f) {
        ar.value(nullptr, f);
        ar.require(f != 0, "the save file has faction 0");
    });
    ar.require(std::is_sorted(t.known.begin(), t.known.end()), "the save file has a trap's sides out of order");
}

template <typename Ar>
void saveMentalBreakerPart(Ar& ar, MentalBreaker& b) {
    ar.value("active", b.active);
    ar.text("def", b.def);
    ar.value("state", b.state);
    ar.require(static_cast<int>(b.state) <= static_cast<int>(BreakState::FireSpree), "the save file has a bad mental break state");
    ar.value("startedAt", b.startedAt);
    ar.value("endsAfter", b.endsAfter);
    ar.value("hardEnd", b.hardEnd);
    ar.value("recoverLevel", b.recoverLevel);
    ar.value("lastEnded", b.lastEnded);
    ar.value("walk", b.walk);
    ar.value("repaths", b.repaths);
    ar.value("pathSlot", b.path.slot);
    ar.value("pathSerial", b.path.serial);
    ar.value("hasGoal", b.hasGoal);
    ar.group("goal", [&] { saveCell(ar, b.goal); });
    ar.value("target", b.target);
    ar.value("done", b.done);
    ar.value("nextAct", b.nextAct);
    ar.value("nextHit", b.nextHit);
    ar.list("visited", b.visited, [&](Entity& e) { ar.value(nullptr, e); });
}

template <typename Ar>
void saveMagazinePart(Ar& ar, Magazine& m) {
    ar.value("rounds", m.rounds);
    ar.require(m.rounds >= 0, "the save file has a magazine with fewer than no rounds");

}

template <typename Ar>
void saveLooksPart(Ar& ar, PawnLooks& l) {
    saveLooks(ar, l);
}

template <typename Ar>
void saveLegacyEntity(Ar& ar, SaveEntity& e) {
    ar.value("id", e.id);
    ar.optional("thing", e.thing, [&](SaveThing& t) { saveThingPart(ar, t); });
    ar.optional("position", e.position, [&](Position& p) { savePositionPart(ar, p); });
    ar.optional("footprint", e.footprint, [&](Footprint& f) { saveFootprintPart(ar, f); });
    ar.optional("stackCount", e.stack, [&](StackCount& s) { saveStackPart(ar, s); });
    ar.optional("hitPoints", e.hitPoints, [&](HitPoints& hp) { saveHitPointsPart(ar, hp); });
    ar.optional("mover", e.mover, [&](Mover& m) { saveMoverPart(ar, m, e.position); });
    ar.optional("worker", e.worker, [&](SaveWorker& w) { saveWorkerPart(ar, w); });
    if (ar.version() >= 4) {
        ar.optional("colonist", e.colonist, [&](Colonist& c) { saveColonistPart(ar, c); });
    }
    if (ar.version() >= 5) {
        ar.optional("health", e.health, [&](SaveHealth& h) { saveHealthPart(ar, h); });
    }
    ar.optional("work", e.work, [&](SaveWorkSettings& w) { saveWorkPart(ar, w); });
    ar.optional("carrying", e.carrying, [&](Carrying& c) { saveCarryingPart(ar, c); });
    if (ar.version() >= 7) {
        ar.value("playerControlled", e.playerControlled);
    }
    if (ar.version() >= 8) {
        ar.optional("needs", e.needs, [&](Needs& n) { saveNeedsPart(ar, n); });
        ar.optional("schedule", e.schedule, [&](Schedule& s) { saveSchedulePart(ar, s); });
        ar.optional("bed", e.bed, [&](Bed& b) { saveBedPart(ar, b); });
    }
    if (ar.version() >= 18) {
        ar.optional("bills", e.bills, [&](SaveBillList& list) { saveBillsPart(ar, list); });
    }
    if (ar.version() >= 10) {
        ar.optional("site", e.site, [&](SaveSite& s) { saveSitePart(ar, s); });
        ar.optional("builtOf", e.builtOf, [&](std::string& stuff) { ar.text("stuff", stuff); });
        ar.optional("marked", e.marked, [&](SaveMark&) {});
    }
    if (ar.version() >= 11) {
        ar.optional("mood", e.mood, [&](Mood& m) { saveMoodPart(ar, m); });
    }
    if (ar.version() >= 12) {
        ar.optional("posture", e.posture, [&](Posture& p) { savePosturePart(ar, p); });
        ar.optional("gear", e.gear, [&](Gear& g) { saveGearPart(ar, g); });
        ar.optional("equippedBy", e.equippedBy, [&](EquippedBy& b) { saveEquippedByPart(ar, b); });
        ar.optional("shooter", e.shooter, [&](Shooter& sh) { saveShooterPart(ar, sh); });
        ar.optional("projectile", e.projectile, [&](SaveProjectile& sp) { saveProjectilePart(ar, sp); });
    }
    if (ar.version() >= 13) {
        ar.optional("door", e.door, [&](Door& d) { saveDoorPart(ar, d); });
    }
    if (ar.version() >= 15) {
        ar.optional("faction", e.faction, [&](Faction& f) { saveFactionPart(ar, f); });
        ar.optional("fighter", e.fighter, [&](Fighter& f) { saveFighterPart(ar, f); });
    }
    if (ar.version() >= 17) {
        ar.optional("magazine", e.magazine, [&](Magazine& m) { saveMagazinePart(ar, m); });
    }
    if (ar.version() >= 16) {
        ar.optional("looks", e.looks, [&](PawnLooks& l) { saveLooksPart(ar, l); });
    }
}

template <typename Ar>
void saveZone(Ar& ar, SaveZone& z) {
    ar.value("id", z.id);
    ar.value("priority", z.priority);
    ar.require(z.priority <= StoragePriority::Critical, "the save file has a bad storage priority");
    ar.list("disallowed", z.disallowed, [&](std::string& def) { ar.text(nullptr, def); });
    ar.list("cells", z.cells, [&](CellPos& c) { saveCell(ar, c); });
}

template <typename Ar>
void savePaths(Ar& ar, PathSavedState& p) {
    ar.value("nextSerial", p.nextSerial);
    ar.value("updates", p.updates);
    ar.list("requests", p.requests, [&](PathSavedRequest& r) {
        ar.value("serial", r.serial);
        ar.value("status", r.status);
        ar.require(static_cast<int>(r.status) <= static_cast<int>(PathStatus::Failed),
                   "the save file has a bad path status");
        ar.group("start", [&] { saveCell(ar, r.start); });
        ar.group("goal", [&] { saveCell(ar, r.goal); });
        ar.value("askedAt", r.askedAt);
        ar.list("path", r.path, [&](CellPos& c) { saveCell(ar, c); });
        if (ar.sectionVersion() >= 3) {  // danger-aware paths (docs/design/danger-paths.md); 2 is PR 650's `vaults`
            ar.value("avoid", r.avoid);
        }
    });
    ar.list("freeSlots", p.freeSlots, [&](uint32_t& slot) { ar.value(nullptr, slot); });
    ar.list("queue", p.queue, [&](uint32_t& slot) { ar.value(nullptr, slot); });
    ar.value("activeWork", p.activeWork);
}

template <typename Ar>
void savePlants(Ar& ar, SavePlants& p) {
    ar.list("defs", p.defs, [&](std::string& s) { ar.text(nullptr, s); });
    ar.list("cells", p.cells, [&](uint32_t& v) { ar.value(nullptr, v); });
    ar.list("defIndex", p.defIndex, [&](uint32_t& v) { ar.value(nullptr, v); });
    ar.list("growth", p.growth, [&](uint32_t& v) { ar.value(nullptr, v); });
    ar.list("ageHours", p.ageHours, [&](uint32_t& v) { ar.value(nullptr, v); });
    if (ar.sectionVersion() >= 2) {
        ar.list("damage", p.damage, [&](uint32_t& v) { ar.value(nullptr, v); });
    } else {
        p.damage.assign(p.cells.size(), 0);  // older saves: every plant unhurt
    }
    ar.require(p.cells.size() == p.defIndex.size() && p.cells.size() == p.growth.size() && p.cells.size() == p.ageHours.size() &&
                   p.cells.size() == p.damage.size(),
               "the save file's plant lists don't match");
    if (ar.sectionVersion() >= 3) {
        ar.value("onlyChanges", p.onlyChanges);
        if (p.onlyChanges) {
            ar.value("origin", p.origin);
            ar.list("hours", p.hours, [&](uint32_t& v) { ar.value(nullptr, v); });
            ar.list("growing", p.growing, [&](uint32_t& v) { ar.value(nullptr, v); });
            ar.list("bare", p.bare, [&](uint32_t& v) { ar.value(nullptr, v); });
        }
    }
}

template <typename Ar>
void saveWeather(Ar& ar, SaveWeather& w) {
    ar.text("current", w.current);
    ar.text("previous", w.previous);
    ar.value("startedAt", w.startedAt);
    ar.value("endsAt", w.endsAt);
    ar.value("rngState", w.rngState);
    ar.value("rngIncrement", w.rngIncrement);
    ar.list("snowCells", w.snowCells, [&](uint32_t& v) { ar.value(nullptr, v); });
    ar.list("snowDepth", w.snowDepth, [&](uint32_t& v) { ar.value(nullptr, v); });
    ar.require(w.snowCells.size() == w.snowDepth.size(), "the save file's snow lists don't match");
}

template <typename Ar>
void saveMineables(Ar& ar, SaveMineables& m) {
    ar.list("defs", m.defs, [&](std::string& s) { ar.text(nullptr, s); });
    ar.list("cells", m.cells, [&](uint32_t& v) { ar.value(nullptr, v); });
    ar.list("defIndex", m.defIndex, [&](uint32_t& v) { ar.value(nullptr, v); });
    ar.list("hitPoints", m.hitPoints, [&](uint32_t& v) { ar.value(nullptr, v); });
    ar.require(m.cells.size() == m.defIndex.size() && m.cells.size() == m.hitPoints.size(),
               "the save file's rock lists don't match");
    if (ar.sectionVersion() >= 2) {
        ar.value("onlyChanges", m.onlyChanges);
        ar.list("dug", m.dug, [&](uint32_t& v) { ar.value(nullptr, v); });
    }
}

template <typename Ar>
void saveDesignations(Ar& ar, SaveDesignations& d) {
    ar.list("cells", d.cells, [&](uint32_t& v) { ar.value(nullptr, v); });
    ar.list("kinds", d.kinds, [&](uint8_t& v) { ar.value(nullptr, v); });
    ar.require(d.cells.size() == d.kinds.size(), "the save file's designation lists don't match");
}

template <typename Ar>
void saveResearch(Ar& ar, ResearchState& r) {
    ar.text("current", r.current);
    ar.value("neolithicStart", r.neolithicStart);
    ar.list("done", r.done, [&](std::string& name) { ar.text(nullptr, name); });
    ar.require(std::is_sorted(r.done.begin(), r.done.end()), "the save file's finished research isn't in order");
    // The progress map is saved as parallel lists in name order.
    std::vector<std::string> names;
    std::vector<double> points;
    for (const auto& [name, value] : r.progress) {
        names.push_back(name);
        points.push_back(value);
    }
    ar.list("progressNames", names, [&](std::string& name) { ar.text(nullptr, name); });
    ar.list("progressPoints", points, [&](double& value) { ar.value(nullptr, value); });
    ar.require(names.size() == points.size(), "the save file's research lists don't match");
    if (Ar::kReading) {
        r.progress.clear();
        for (size_t i = 0; i < names.size(); ++i) {
            ar.require(points[i] >= 0.0 && points[i] < 1.0e9, "the save file has impossible research progress");
            r.progress[names[i]] = points[i];
        }
    }
}

template <typename Ar>
void saveShip(Ar& ar, ShipState& s) {
    ar.value("phase", s.phase);
    ar.require(static_cast<int>(s.phase) <= static_cast<int>(ShipPhase::Launched), "the save file has a bad ship phase");
    ar.value("reactor", s.reactor);
    ar.value("startedAt", s.startedAt);
    ar.value("nextWave", s.nextWave);
    ar.value("waves", s.waves);
    ar.value("escaped", s.escaped);
    ar.value("launchedAt", s.launchedAt);
    ar.list("caskets", s.caskets, [&](Entity& e) { ar.value(nullptr, e); });
    ar.list("riders", s.riders, [&](Entity& e) { ar.value(nullptr, e); });
}

template <typename Ar>
void saveShipGuns(Ar& ar, std::vector<ShipGunState>& guns) {
    ar.list("guns", guns, [&](ShipGunState& g) {
        ar.value("yaw", g.yaw);
        ar.value("pitch", g.pitch);
        ar.value("hasTarget", g.hasTarget);
        ar.value("onTarget", g.onTarget);
        ar.value("atX", g.target.at.x);
        ar.value("atY", g.target.at.y);
        ar.value("atZ", g.target.at.z);
        ar.value("goX", g.target.velocity.x);
        ar.value("goY", g.target.velocity.y);
        ar.value("goZ", g.target.velocity.z);
        ar.list("barrels", g.barrels, [&](ShipBarrelState& b) {
            ar.value("wait", b.wait);
            ar.value("left", b.left);
            ar.value("recoil", b.recoil);
        });
    });
}

template <typename Ar>
void saveStarship(Ar& ar, StarshipState& s) {
    ar.value("stage", s.stage);
    ar.require(static_cast<int>(s.stage) <= static_cast<int>(StarshipStage::Jumped), "the save file has a bad starship stage");
    ar.value("dockX", s.dockX);
    ar.value("dockY", s.dockY);
    ar.value("dockYaw", s.dockYaw);
    ar.list("done", s.done, [&](int& n) { ar.value(nullptr, n); });
    ar.value("startedAt", s.startedAt);
    ar.value("nextWave", s.nextWave);
    ar.value("waves", s.waves);
    ar.value("lastSiege", s.lastSiege);
    ar.value("fuel", s.fuel);
    ar.require(std::isfinite(s.fuel) && s.fuel >= 0.0f, "the save file has a bad starship tank");
    ar.value("craft", s.craft);
    ar.value("craftMap", s.craftMap);
    ar.value("craftPhase", s.craftPhase);
    ar.value("orbit", s.orbit);
    ar.value("holdFire", s.holdFire);
    ar.value("escaped", s.escaped);
    ar.value("jumpedAt", s.jumpedAt);
    saveShipGuns(ar, s.guns);
    ar.list("parts", s.parts, [&](double& health) { ar.value(nullptr, health); });
    ar.value("refit", s.refit);
    ar.require(std::isfinite(s.refit) && s.refit >= 0.0f, "the save file has a bad starship refit");
}

// A machine, on a map (section "aircraft") or on the road with a caravan (section "roadTraffic"); `version` is section "aircraft"'s.
template <typename Ar>
void saveMachine(Ar& ar, Aircraft& a, int version) {
    ar.value("id", a.id);
    ar.text("def", a.defName);
    ar.value("faction", a.faction);
    ar.value("phase", a.phase);
    ar.require(static_cast<int>(a.phase) <= static_cast<int>(AircraftPhase::Taxiing), "the save file has a bad aircraft phase");
    ar.value("phaseStep", a.phaseStep);
    ar.value("x", a.x);
    ar.value("y", a.y);
    ar.value("z", a.z);
    ar.value("vx", a.vx);
    ar.value("vy", a.vy);
    ar.value("vz", a.vz);
    ar.value("yaw", a.yaw);
    ar.value("pitch", a.pitch);
    ar.value("roll", a.roll);
    ar.value("tilt", a.tilt);
    ar.value("gear", a.gear);
    ar.value("spin", a.spin);
    ar.value("turretYaw", a.turretYaw);
    ar.value("gunPitch", a.gunPitch);
    ar.value("hp", a.hp);
    ar.value("rider", a.rider);
    ar.value("order", a.order);
    ar.require(static_cast<int>(a.order) <= static_cast<int>(AircraftOrder::Ferry), "the save file has a bad aircraft order");
    ar.value("cx", a.cx);
    ar.value("cy", a.cy);
    ar.value("padX", a.padX);
    ar.value("padY", a.padY);
    ar.value("padYaw", a.padYaw);
    ar.value("target", a.target);
    ar.value("retargetIn", a.retargetIn);
    ar.value("run", a.run);
    ar.value("gunCooldown", a.gunCooldown);
    ar.value("burstLeft", a.burstLeft);
    ar.value("rocketsLeft", a.rocketsLeft);
    ar.value("rocketCooldown", a.rocketCooldown);
    ar.value("muzzleNext", a.muzzleNext);
    ar.value("shotsFired", a.shotsFired);
    ar.value("spinRoll", a.spinRoll);
    if (version >= 2) {  // the rider's aim and minigun (sneed 2026-12-03)
        ar.value("aimPitch", a.aimPitch);
        ar.value("heat", a.heat);
        ar.value("spinUp", a.spinUp);
    }
    if (version >= 3) {  // ground vehicles (the quad bike)
        ar.value("steer", a.steer);
        ar.value("wheel", a.wheel);
        // The rider's last input, still fresh for a few steps after it came (a save mid-ride plays on the same).
        ar.value("inFx", a.input.fx);
        ar.value("inFy", a.input.fy);
        ar.value("inUp", a.input.up);
        ar.value("inAimX", a.input.aimX);
        ar.value("inAimY", a.input.aimY);
        ar.value("inAimZ", a.input.aimZ);
        ar.value("inHasAim", a.input.hasAim);
        ar.value("inFire", a.input.fire);
        ar.value("inBoost", a.input.boost);
        ar.value("inStep", a.input.step);
    }
    if (version >= 4) {  // chemfuel in the tank (oil.md)
        ar.value("fuel", a.fuel);
        ar.require(std::isfinite(a.fuel) && a.fuel <= 1.0e6f, "the save file has a bad vehicle tank");
    }
    if (version >= 5) {  // taken to work (sky-rocks.md)
        ar.value("workUse", a.workUse);
        ar.value("goalZ", a.goalZ);
        ar.require(std::isfinite(a.goalZ), "the save file has a bad aircraft");
    }
    if (version >= 6) {  // the player's own to call (mount-calls.md)
        ar.value("ownMount", a.own.mount);
        ar.value("ownFormer", a.own.former);
        ar.value("ownSerial", a.own.serial);
        ar.value("alone", a.alone);
    }
    if (version >= 7) {  // its place, and rolled in and out of hangars (air-traffic.md)
        ar.value("cleared", a.cleared);
        ar.value("padLevel", a.padLevel);
        ar.value("waitSince", a.waitSince);
        ar.value("rollX", a.rollX);
        ar.value("rollY", a.rollY);
        ar.value("rollYaw", a.rollYaw);
        ar.value("rollThen", a.rollThen);
        ar.require(a.padLevel >= 0 && a.padLevel <= Map::kSkyLevel && a.rollThen <= 3 && std::isfinite(a.rollX) && std::isfinite(a.rollY) && std::isfinite(a.rollYaw),
                   "the save file has a bad aircraft");
    }
    ar.require(std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z) && std::isfinite(a.hp),
               "the save file has a bad aircraft");
    if (version >= 8) {  // where it lives, while a caravan has it (road-traffic.md)
        ar.value("baseTile", a.baseTile);
        ar.value("baseX", a.baseX);
        ar.value("baseY", a.baseY);
        ar.require(std::isfinite(a.baseX) && std::isfinite(a.baseY), "the save file has a bad aircraft");
    }
}

// People on the roads, and the colony's cars with its caravans (docs/design/road-traffic.md).
template <typename Ar>
void saveTraffic(Ar& ar, SaveData& d) {
    RoadState& s = d.traffic;
    ar.value("nextId", s.nextId);
    ar.value("lookedAt", s.lookedAt);
    ar.value("carsOn", s.carsOn);
    ar.value("outingsOn", s.outingsOn);
    ar.value("outing", s.outing);
    ar.value("outingTile", s.outingTile);
    ar.value("outingLeg", s.outingLeg);
    ar.value("outingUntil", s.outingUntil);
    ar.value("nextOuting", s.nextOuting);
    std::vector<std::pair<uint32_t, int64_t>> busy(s.busy.begin(), s.busy.end());
    ar.list("busy", busy, [&](std::pair<uint32_t, int64_t>& b) {
        ar.value("key", b.first);
        ar.value("until", b.second);
    });
    s.busy = std::map<uint32_t, int64_t>(busy.begin(), busy.end());
    ar.list("runs", s.runs, [&](RoadRun& r) {
        ar.value("id", r.id);
        ar.value("key", r.key);
        ar.value("visit", r.visit);
        ar.value("caravan", r.caravan);
        ar.value("leaving", r.leaving);
        ar.text("faction", r.faction);
        ar.value("phase", r.phase);
        ar.value("craft", r.craft);
        ar.list("people", r.people, [&](Entity& e) { ar.value(nullptr, e); });
        ar.list("way", r.way, [&](std::pair<float, float>& p) {
            ar.value("x", p.first);
            ar.value("y", p.second);
            ar.require(std::isfinite(p.first) && std::isfinite(p.second), "the save file has a bad road");
        });
        ar.value("next", r.next);
        ar.value("callAt", r.callAt);
        ar.value("homecoming", r.homecoming);
        ar.value("staying", r.staying);
        ar.value("nextTile", r.nextTile);
        ar.value("fromTile", r.fromTile);
        ar.value("until", r.until);
        ar.value("quietSince", r.quietSince);
        ar.value("cameAt", r.cameAt);
        ar.value("strollAt", r.strollAt);
        ar.value("stuck", r.stuck);
        ar.value("backing", r.backing);
        ar.value("held", r.held);
        ar.value("tries", r.tries);
        ar.value("atEdge", r.atEdge);
    });
    // The caravans' cars, by caravan.
    struct Garage {
        int caravan = 0;
        std::vector<uint32_t> cars;
        std::vector<Aircraft> rides;
    };
    std::vector<Garage> garages;
    for (const Caravan& c : d.caravans) {
        if (!c.cars.empty() || !c.rides.empty()) {
            garages.push_back({c.id, c.cars, c.rides});
        }
    }
    ar.list("garages", garages, [&](Garage& g) {
        ar.value("caravan", g.caravan);
        ar.list("cars", g.cars, [&](uint32_t& id) { ar.value(nullptr, id); });
        ar.list("rides", g.rides, [&](Aircraft& a) { saveMachine(ar, a, 8); });
    });
    for (Garage& g : garages) {
        for (Caravan& c : d.caravans) {
            if (c.id == g.caravan) {
                c.cars = std::move(g.cars);
                c.rides = std::move(g.rides);
            }
        }
    }
}

template <typename Ar>
void saveCaravans(Ar& ar, SaveData& d) {
    ar.value("nextId", d.caravanNextId);
    ar.list("caravans", d.caravans, [&](Caravan& c) {
        ar.value("id", c.id);
        ar.value("state", c.state);
        ar.require(static_cast<int>(c.state) <= static_cast<int>(CaravanState::Waiting), "the save file has a bad caravan state");
        ar.list("members", c.members, [&](CaravanWalker& w) {
            ar.value("pawn", w.pawn);
            ar.value("walk", w.walk);
            ar.value("repaths", w.repaths);
            ar.value("pathSlot", w.path.slot);
            ar.value("pathSerial", w.path.serial);
        });
        ar.list("items", c.items, [&](Entity& e) { ar.value(nullptr, e); });
        ar.value("tile", c.tile);
        ar.value("cameFrom", c.cameFrom);
        ar.value("destination", c.destination);
        ar.list("path", c.path, [&](int& t) { ar.value(nullptr, t); });
        ar.value("progress", c.progress);
        ar.value("cost", c.cost);
        ar.group("exit", [&] { saveCell(ar, c.exit); });
        ar.value("formedAt", c.formedAt);
    });
}

template <typename Ar>
void savePods(Ar& ar, SaveData& d) {
    ar.value("nextGroup", d.podNextGroup);
    ar.value("nextFlight", d.podNextFlight);
    ar.list("groups", d.podGroups, [&](PodGroup& g) {
        ar.value("id", g.id);
        ar.value("state", g.state);
        ar.require(static_cast<int>(g.state) <= static_cast<int>(PodGroupState::Ready), "the save file has a bad pod group state");
        ar.list("pods", g.pods, [&](Entity& e) { ar.value(nullptr, e); });
        ar.list("wanted", g.wanted, [&](Entity& e) { ar.value(nullptr, e); });
        ar.list("passengers", g.passengers, [&](PodWalker& w) {
            ar.value("pawn", w.pawn);
            ar.value("walk", w.walk);
            ar.value("repaths", w.repaths);
            ar.value("pathSlot", w.path.slot);
            ar.value("pathSerial", w.path.serial);
            ar.group("to", [&] { saveCell(ar, w.to); });
        });
        ar.list("loaded", g.loaded, [&](Entity& e) { ar.value(nullptr, e); });
        ar.group("spot", [&] { saveCell(ar, g.spot); });
    });
    ar.list("flights", d.podFlights, [&](PodFlight& f) {
        ar.value("id", f.id);
        ar.list("pawns", f.pawns, [&](Entity& e) { ar.value(nullptr, e); });
        ar.list("items", f.items, [&](Entity& e) { ar.value(nullptr, e); });
        ar.value("pods", f.pods);
        ar.value("from", f.from);
        ar.value("to", f.to);
        ar.value("arrival", f.arrival);
        ar.require(static_cast<int>(f.arrival) <= static_cast<int>(PodArrival::Gift), "the save file has a bad pod arrival");
        ar.group("cell", [&] { saveCell(ar, f.cell); });
        ar.value("progress", f.progress);
        ar.value("seconds", f.seconds);
    });
}

template <typename Ar>
void saveTravel(Ar& ar, TravelState& s) {
    ar.value("kind", s.kind);
    ar.require(static_cast<int>(s.kind) <= static_cast<int>(SkipKind::Travel), "the save file has a bad skip kind");
    ar.value("startedAt", s.startedAt);
    ar.value("endsAt", s.endsAt);
    ar.value("pawn", s.pawn);
    ar.value("destX", s.destX);
    ar.value("destY", s.destY);
    ar.value("nights", s.nights);
    ar.value("travels", s.travels);
    ar.value("skipped", s.skipped);
    ar.list("visited", s.visited, [&](uint32_t& index) { ar.value(nullptr, index); });
}

template <typename Ar>
void saveDrugs(Ar& ar, SaveData& d) {
    ar.list("pawns", d.drugPawns, [&](SaveDrugPawn& p) {
        ar.value("pawn", p.pawn);
        ar.text("policy", p.policy);
        ar.value("searchAfter", p.searchAfter);
        if (ar.sectionVersion() >= 2) {  // binges
            ar.value("bingeUntil", p.bingeUntil);
            ar.text("bingeChemical", p.bingeChemical);
        }
        ar.list("edits", p.edits, [&](SaveDrugEntry& e) {
            ar.text("drug", e.drug);
            ar.value("forAddiction", e.forAddiction);
            ar.value("forJoy", e.forJoy);
            ar.value("scheduled", e.scheduled);
            ar.value("daysFrequency", e.daysFrequency);
            ar.value("moodBelow", e.moodBelow);
            ar.value("joyBelow", e.joyBelow);
            ar.require(e.daysFrequency > 0.0f && e.daysFrequency <= 1000.0f, "the save file has an impossible drug frequency");
        });
        ar.list("chemicals", p.chemicals, [&](SaveDrugChemical& c) {
            ar.text("chemical", c.chemical);
            ar.value("tolerance", c.tolerance);
            ar.value("addicted", c.addicted);
            ar.value("need", c.need);
            ar.value("progress", c.progress);
            ar.value("armed", c.armed);
            ar.require(c.tolerance >= 0.0f && c.tolerance <= 1.0f && c.need >= 0.0f && c.need <= 1.0f && c.progress >= 0.0f &&
                           c.progress <= 1.0f,
                       "the save file has an impossible drug record");
        });
        ar.list("last", p.last, [&](SaveDrugDose& dose) {
            ar.text("drug", dose.drug);
            ar.value("at", dose.at);
        });
    });
}

template <typename Ar>
void saveTalents(Ar& ar, SaveData& d) {
    ar.list("pawns", d.talentPawns, [&](Entity& pawn) { ar.value(nullptr, pawn); });
    ar.list("xp", d.talentXp, [&](int64_t& xp) { ar.value(nullptr, xp); });
    ar.list("names", d.talentNames, [&](std::vector<std::string>& names) {
        ar.list(nullptr, names, [&](std::string& name) { ar.text(nullptr, name); });
    });
    ar.list("ranks", d.talentRanks, [&](std::vector<int32_t>& ranks) {
        ar.list(nullptr, ranks, [&](int32_t& rank) { ar.value(nullptr, rank); });
    });
    ar.require(d.talentPawns.size() == d.talentXp.size() && d.talentPawns.size() == d.talentNames.size() &&
                   d.talentPawns.size() == d.talentRanks.size(),
               "the save file's talent lists don't match");
    for (size_t i = 0; i < d.talentPawns.size(); ++i) {
        ar.require(d.talentNames[i].size() == d.talentRanks[i].size(), "the save file's talent lists don't match");
    }
    if (ar.sectionVersion() >= 2) {
        ar.list("moments", d.talentMoments, [&](SaveData::TalentMoment& m) {
            const auto steps = [&](const char* key, std::vector<int32_t>& list) {
                ar.list(key, list, [&](int32_t& value) { ar.value(nullptr, value); });
                ar.require(list.size() == m.moves.size(), "the save file's talent moves don't match");
            };
            ar.list("moves", m.moves, [&](std::string& name) { ar.text(nullptr, name); });
            steps("active", m.active);
            steps("cooldown", m.cooldown);
            steps("cooldownFrom", m.cooldownFrom);
            ar.value("barrier", m.barrier);
            ar.value("killLeft", m.killLeft);
            ar.value("stillFor", m.stillFor);
            ar.value("lastX", m.lastX);
            ar.value("lastY", m.lastY);
            ar.value("hurt", m.hurt);
            if (ar.sectionVersion() >= 3) {
                ar.value("bonus", m.bonus);
            }
            if (ar.sectionVersion() >= 4) {
                ar.list("spent", m.spent, [&](float& value) { ar.value(nullptr, value); });
                ar.require(m.spent.size() == m.moves.size(), "the save file's talent moves don't match");
            }
        });
        ar.require(d.talentMoments.size() == d.talentPawns.size(), "the save file's talent lists don't match");
    }
}

template <typename Ar>
void saveRoomStatsSection(Ar& ar, SaveData& d) {
    d.hasRoomStats = true;
    ar.list("floors", d.floors, [&](SaveFloor& f) {
        ar.value("cell", f.cell);
        ar.text("def", f.def);
        if (ar.sectionVersion() >= 3) {
            ar.text("stuff", f.stuff);  // 3: floors keep their material (sneed 2026-12-07)
        }
    });
    ar.list("filth", d.filth.piles, [&](FilthState::Entry& e) {
        ar.value("cell", e.cell);
        ar.text("kind", e.kind);
        ar.value("thickness", e.thickness);
        if (ar.sectionVersion() >= 2) {
            ar.value("wetAt", e.wetAt);  // 2: when the pile was last added to (blood fades by its age)
        }
    });
    ar.list("carriers", d.filth.carriers, [&](FilthState::Carrier& c) {
        ar.value("pawn", c.pawn);
        ar.value("lastCell", c.lastCell);
        ar.list("carried", c.carried, [&](std::pair<std::string, int>& p) {
            ar.text("kind", p.first);
            ar.value("count", p.second);
        });
    });
    ar.value("filthRngState", d.filth.rngState);
    ar.value("filthRngIncrement", d.filth.rngIncrement);
    ar.list("beautyNeeds", d.roomStats.needs, [&](RoomStatsState::Need& n) {
        ar.value("pawn", n.pawn);
        ar.value("level", n.level);
        ar.value("perceived", n.perceived);
        ar.value("sampledAt", n.sampledAt);
    });
}

// Formats 6 to 19, read only: one long layout, each format adding to it.
template <typename Ar>
void saveLegacyData(Ar& ar, SaveData& d) {
    ar.text("simVersion", d.simVersion);
    ar.value("defsHash", d.defsHash);
    ar.group("settings", [&] { saveSettings(ar, d.settings); });
    ar.value("seconds", d.seconds);
    ar.value("rngState", d.rngState);
    ar.value("rngIncrement", d.rngIncrement);
    ar.value("groundHash", d.groundHash);
    ar.optional("stockpile", d.stockpile, [&](CellPos& c) { saveCell(ar, c); });
    ar.list("haulers", d.haulers, [&](uint32_t& id) { ar.value(nullptr, id); });
    ar.value("hauls", d.hauls);
    ar.value("failedJobs", d.failedJobs);
    if (ar.version() >= 3) {
        ar.value("repaths", d.repaths);
    }
    ar.list("setupErrors", d.setupErrors, [&](std::string& s) { ar.text(nullptr, s); });
    ar.value("submitted", d.submitted);
    ar.list("pending", d.pending, [&](SavePending& p) {
        ar.value("id", p.id);
        saveCommand(ar, p.command, nullptr);
    });
    ar.list("commandLog", d.commandLog, [&](LoggedCommand& logged) {
        ar.value("step", logged.step);
        saveCommand(ar, logged.command, nullptr);
    });
    ar.list("checkpoints", d.checkpoints, [&](Checkpoint& c) {
        ar.value("step", c.step);
        ar.value("hash", c.hash);
    });
    ar.list("freeIds", d.freeIds, [&](uint32_t& id) { ar.value(nullptr, id); });
    ar.list("entities", d.entities, [&](SaveEntity& e) { saveLegacyEntity(ar, e); });
    if (ar.version() >= 2) {
        ar.group("paths", [&] { savePaths(ar, d.paths); });
    }
    ar.value("nextZoneId", d.nextZoneId);
    ar.list("zones", d.zones, [&](SaveZone& z) { saveZone(ar, z); });
    if (ar.version() >= 9) {
        ar.group("plants", [&] { savePlants(ar, d.plants); });
    }
    if (ar.version() >= 14) {
        d.hasRock = true;
        ar.group("mineables", [&] { saveMineables(ar, d.mineables); });
        ar.group("designations", [&] { saveDesignations(ar, d.designations); });
    }
}

template <typename Ar>
void saveGuest(Ar& ar, GuestInfo& g) {
    ar.value("seed", g.seed);
    ar.text("first", g.first);
    ar.text("nick", g.nick);
    ar.text("last", g.last);
    ar.value("female", g.female);
    ar.value("quest", g.quest);
}

// What was drawn for a quest that uses the world (Errands.h).
template <typename Ar>
void saveErrand(Ar& ar, Errand& e) {
    ar.value("seed", e.seed);
    ar.text("giver", e.giver);
    ar.text("foe", e.foe);
    ar.text("placeKey", e.placeKey);
    ar.text("placeKind", e.placeKind);
    ar.value("town", e.town);
    ar.text("cargo", e.cargo);
    ar.value("cargoCount", e.cargoCount);
    ar.group("guest", [&] { saveGuest(ar, e.guest); });
    ar.value("guestOut", e.guestOut);
    ar.text("twist", e.twist);
    ar.value("twistAt", e.twistAt);
    ar.text("decision", e.decision);
    ar.value("decideBy", e.decideBy);
    ar.value("payFactor", e.payFactor);
    ar.value("goodwill", e.goodwill);
    ar.text("ending", e.ending);
    ar.value("chain", e.chain);
    ar.list("words", e.words, [&](std::pair<std::string, std::string>& w) {
        ar.text("slot", w.first);
        ar.text("text", w.second);
    });
}

template <typename Ar>
void saveQuests(Ar& ar, QuestSystemState& q) {
    ar.value("next", q.next);
    ar.list("quests", q.quests, [&](Quest& quest) {
        ar.value("id", quest.id);
        ar.text("kind", quest.kind);
        ar.value("state", quest.state);
        ar.require(static_cast<int>(quest.state) <= static_cast<int>(QuestState::Expired), "the save file has a bad quest state");
        ar.value("offeredAt", quest.offeredAt);
        ar.value("expiresAt", quest.expiresAt);
        ar.value("acceptedAt", quest.acceptedAt);
        ar.value("launchAt", quest.launchAt);
        ar.value("deadline", quest.deadline);
        ar.value("launched", quest.launched);
        ar.value("count", quest.count);
        ar.value("points", quest.points);
        if (ar.sectionVersion() >= 4) {  // 4: how much effort a quest asks
            ar.value("effort", quest.effort);
        }
        ar.text("faction", quest.faction);
        ar.value("squad", quest.squad);
        ar.list("people", quest.people, [&](Entity& p) { ar.value(nullptr, p); });
        ar.list("rewards", quest.rewards, [&](Quest::Reward& r) {
            ar.text("thing", r.thing);
            ar.value("count", r.count);
        });
        if (ar.sectionVersion() >= 2) {  // 2: the main story
            ar.list("stepsDone", quest.stepsDone, [&](uint8_t& done) { ar.value(nullptr, done); });
            ar.list("stepsHave", quest.stepsHave, [&](int& have) { ar.value(nullptr, have); });
            ar.value("stepAt", quest.stepAt);
        }
        if (ar.sectionVersion() >= 3) {  // 3: quests that use the world
            ar.group("errand", [&] { saveErrand(ar, quest.errand); });
        }
        if (ar.sectionVersion() >= 5) {  // 5: a quest under way holds events
            ar.value("startedAt", quest.startedAt);
            ar.value("seenAt", quest.seenAt);
            ar.value("committed", quest.committed);
        }
    });
    if (ar.sectionVersion() >= 3) {
        ar.list("errandRaids", q.errandRaids, [&](ErrandRaid& r) {
            ar.text("faction", r.faction);
            ar.value("share", r.share);
            ar.value("at", r.at);
        });
        ar.list("errandsDue", q.errandsDue, [&](ErrandDue& due) {
            ar.text("job", due.job);
            ar.text("giver", due.giver);
            ar.value("town", due.town);
            ar.value("chain", due.chain);
            ar.value("at", due.at);
        });
        ar.list("errandPlaces", q.errandPlaces, [&](ErrandPlace& p) {
            ar.text("key", p.key);
            ar.text("name", p.name);
        });
        saveTuning(ar, q.tuning);
    }
    ar.require(q.next > 0, "the save file has a bad quest counter");
    if (ar.sectionVersion() >= 2) {
        ar.value("storyBegun", q.storyBegun);
        ar.list("logs", q.logs, [&](FoundLog& log) {
            ar.text("name", log.name);
            ar.value("at", log.at);
            ar.value("read", log.read);
        });
    }
    if (ar.sectionVersion() >= 6) {  // 6: the ship's persona
        ar.group("persona", [&] {
            ar.text("name", q.persona.name);
            ar.value("since", q.persona.since);
            ar.value("quietUntil", q.persona.quietUntil);
            ar.list("said", q.persona.said, [&](PersonaSaid& s) {
                ar.text("id", s.id);
                ar.value("at", s.at);
                ar.value("heard", s.heard);
            });
            ar.list("happened", q.persona.happened, [&](std::string& what) { ar.text(nullptr, what); });
        });
    }
    if (ar.sectionVersion() >= 7) {  // 7: the story's own things, and villages that come up
        ar.list("items", q.items, [&](QuestItem& item) {
            ar.text("name", item.name);
            ar.value("at", item.at);
        });
        ar.list("villages", q.villages, [&](StoryVillage& v) {
            ar.text("quest", v.quest);
            ar.text("faction", v.faction);
            ar.text("name", v.name);
            ar.value("tile", v.tile);
            ar.value("since", v.since);
            ar.value("entered", v.entered);
            ar.value("chiefDead", v.chiefDead);
            ar.value("headTaken", v.headTaken);
            ar.value("toldAway", v.toldAway);
        });
    }
}

// Remnant clusters (docs/design/mech-clusters.md): those on the map and what is still falling.
template <typename Ar>
void saveClusters(Ar& ar, ClusterState& state, std::vector<std::pair<std::string, std::string>>& fallDefs) {
    const auto role = [&](ClusterRole& r) {
        ar.value("role", r);
        ar.require(static_cast<int>(r) <= static_cast<int>(ClusterRole::Cover), "the save file has a bad cluster piece");
    };
    ar.value("rngState", state.rngState);
    ar.value("rngIncrement", state.rngIncrement);
    ar.value("nextId", state.nextId);
    ar.list("clusters", state.clusters, [&](MechCluster& c) {
        ar.value("id", c.id);
        ar.value("phase", c.phase);
        ar.require(static_cast<int>(c.phase) <= static_cast<int>(ClusterPhase::Beaten), "the save file has a bad cluster");
        ar.group("centre", [&] { saveCell(ar, c.centre); });
        ar.value("radius", c.radius);
        ar.value("points", c.points);
        ar.value("bornAt", c.bornAt);
        ar.value("wakesAt", c.wakesAt);
        ar.value("noticed", c.noticed);
        ar.value("landed", c.landed);
        ar.text("weather", c.weather);
        ar.value("female", c.female);
        ar.value("killed", c.killed);
    });
    ar.list("falls", state.falls, [&](SkyFall& f) {
        ar.value("id", f.id);
        ar.value("cluster", f.cluster);
        role(f.role);
        ar.group("cell", [&] { saveCell(ar, f.cell); });
        ar.value("rot", f.rot);
        ar.require(static_cast<int>(f.rot) <= static_cast<int>(Rot4::West), "the save file has a bad rotation");
        ar.value("rides", f.rides);
        ar.value("startsAt", f.startsAt);
        ar.value("landsAt", f.landsAt);
    });
    ar.list("fallDefs", fallDefs, [&](std::pair<std::string, std::string>& names) {
        ar.text("def", names.first);
        ar.text("stuff", names.second);
    });
    ar.require(fallDefs.size() == state.falls.size(), "the save file has bad falling pieces");
}

// Places to explore (docs/design/explore-sites.md): those on the map, and what quests asked for on any.
template <typename Ar>
void saveSites(Ar& ar, SiteState& state) {
    ar.list("ground", state.ground, [&](SiteGround& g) {
        saveCell(ar, g.cell);
        ar.value("terrain", g.terrain);
    });
    ar.list("sites", state.sites, [&](Site& s) {
        ar.text("key", s.key);
        ar.text("kind", s.kind);
        ar.text("tale", s.tale);
        ar.text("guards", s.guards);
        ar.value("seed", s.seed);
        ar.group("rect", [&] { saveRect(ar, s.rect); });
        ar.group("entrance", [&] { saveCell(ar, s.entrance); });
        ar.group("deep", [&] { saveCell(ar, s.deep); });
        ar.value("points", s.points);
        ar.value("stocked", s.stocked);
        ar.value("awake", s.awake);
        ar.value("manned", s.manned);
        ar.value("entered", s.entered);
        ar.value("reached", s.reached);
        ar.value("cleared", s.cleared);
        ar.list("rooms", s.rooms, [&](SiteRoomInfo& r) {
            ar.text("role", r.role);
            ar.group("rect", [&] { saveRect(ar, r.rect); });
        });
        ar.list("posts", s.posts, [&](CellPos& c) { saveCell(ar, c); });
        ar.list("guardList", s.guardList, [&](SiteGuard& g) {
            ar.text("kind", g.kind);
            ar.group("cell", [&] { saveCell(ar, g.cell); });
            ar.value("pawn", g.pawn);
            ar.value("gone", g.gone);
            if (ar.sectionVersion() >= 5) {
                ar.value("boss", g.boss);
            }
        });
        ar.list("loot", s.loot, [&](SiteLoot& l) {
            ar.text("table", l.table);
            ar.group("cell", [&] { saveCell(ar, l.cell); });
        });
        ar.list("items", s.items, [&](SiteItem& i) {
            ar.text("id", i.id);
            ar.text("thing", i.thing);
            ar.value("count", i.count);
            ar.group("cell", [&] { saveCell(ar, i.cell); });
            ar.value("item", i.item);
            ar.value("taken", i.taken);
        });
        ar.list("clues", s.clues, [&](SiteClue& c) {
            ar.text("id", c.id);
            ar.text("title", c.title);
            ar.text("text", c.text);
            ar.group("cell", [&] { saveCell(ar, c.cell); });
            ar.value("read", c.read);
        });
        if (ar.sectionVersion() >= 2) {  // 2: people held there, claiming a place
            ar.list("captives", s.captives, [&](SiteCaptive& c) {
                ar.group("who", [&] { saveGuest(ar, c.who); });
                ar.group("cell", [&] { saveCell(ar, c.cell); });
                ar.value("pawn", c.pawn);
                ar.value("freed", c.freed);
                ar.value("dead", c.dead);
            });
            ar.text("captiveSide", s.captiveSide);
            ar.text("leader", s.leader);
            ar.value("claimed", s.claimed);
            ar.value("returnAt", s.returnAt);
        }
        if (ar.sectionVersion() >= 3) {  // 3: things that are used there
            ar.list("uses", s.uses, [&](SiteUse& u) {
                ar.text("id", u.id);
                ar.text("thing", u.thing);
                ar.group("cell", [&] { saveCell(ar, u.cell); });
                ar.value("rot", u.rot);
                ar.require(static_cast<int>(u.rot) <= static_cast<int>(Rot4::West), "the save file has a bad rotation");
                ar.value("entity", u.entity);
                ar.value("used", u.used);
                if (ar.sectionVersion() >= 4) {  // 4: when, for what stands there afterwards
                    ar.value("usedAt", u.usedAt);
                }
                if (ar.sectionVersion() >= 6) {  // 6: things with a second use, places with nothing to take
                    ar.value("again", u.again);
                }
            });
        }
        if (ar.sectionVersion() >= 5) {  // 5: gates, and guards who wait behind them
            ar.list("gates", s.gates, [&](SiteGate& g) {
                ar.text("id", g.id);
                ar.text("thing", g.thing);
                ar.group("cell", [&] { saveCell(ar, g.cell); });
                ar.value("rot", g.rot);
                ar.require(static_cast<int>(g.rot) <= static_cast<int>(Rot4::West), "the save file has a bad rotation");
                ar.list("keys", g.keys, [&](std::string& key) { ar.text(nullptr, key); });
                ar.value("guardian", g.guardian);
                ar.value("open", g.open);
                ar.value("entity", g.entity);
            });
            ar.text("behind", s.behind);
            ar.value("nearM", s.nearM);
        }
    });
    ar.list("asked", state.asked, [&](SitePromise& p) {
        ar.text("key", p.ask.key);
        ar.text("kind", p.ask.kind);
        ar.value("askTile", p.ask.tile);
        ar.value("minHops", p.ask.minHops);
        ar.value("maxHops", p.ask.maxHops);
        ar.value("points", p.ask.points);
        ar.text("guards", p.ask.guards);
        ar.value("minDistanceM", p.ask.minDistanceM);
        ar.value("maxDistanceM", p.ask.maxDistanceM);
        ar.list("items", p.ask.items, [&](SiteAsk::Item& i) {
            ar.text("id", i.id);
            ar.text("thing", i.thing);
            ar.value("count", i.count);
        });
        ar.list("clues", p.ask.clues, [&](SiteAsk::Clue& c) {
            ar.text("id", c.id);
            ar.text("title", c.title);
            ar.text("text", c.text);
            if (ar.sectionVersion() >= 3) {
                ar.value("extra", c.extra);
            }
        });
        ar.value("tile", p.tile);
        ar.value("built", p.built);
        if (ar.sectionVersion() >= 2) {
            ar.list("captives", p.ask.captives, [&](GuestInfo& g) { saveGuest(ar, g); });
            ar.text("captiveSide", p.ask.captiveSide);
            ar.text("leader", p.ask.leader);
        }
        if (ar.sectionVersion() >= 3) {
            ar.list("uses", p.ask.uses, [&](SiteAsk::Use& u) {
                ar.text("id", u.id);
                ar.text("thing", u.thing);
                ar.text("room", u.room);
            });
        }
        if (ar.sectionVersion() >= 6) {
            ar.value("bare", p.ask.bare);
        }
    });
}

template <typename Ar>
void saveRaids(Ar& ar, RaidState& r) {
    ar.list("factions", r.factions, [&](std::string& f) { ar.text(nullptr, f); });
    ar.list("squads", r.squads, [&](Squad& s) {
        ar.value("id", s.id);
        ar.text("faction", s.faction);
        ar.value("side", s.side);
        ar.value("points", s.points);
        ar.value("started", s.started);
        ar.value("arrivedAt", s.arrivedAt);
        ar.value("giveUpAt", s.giveUpAt);
        ar.value("state", s.state);
        ar.require(static_cast<int>(s.state) <= static_cast<int>(SquadState::Rout), "the save file has a bad squad state");
        if (ar.sectionVersion() >= 2) {  // F12
            ar.value("strategy", s.strategy);
            ar.require(static_cast<int>(s.strategy) < kRaidStrategyCount, "the save file has a bad raid strategy");
            ar.value("hasBreach", s.hasBreach);
            ar.group("breach", [&] { saveCell(ar, s.breach); });
            ar.group("breachFrom", [&] { saveCell(ar, s.breachFrom); });
        }
        if (ar.sectionVersion() >= 3) {  // sieges (docs/design/sieges.md)
            ar.group("siege", [&] {
                Siege& g = s.siege;
                ar.value("stage", g.stage);
                ar.require(static_cast<int>(g.stage) <= static_cast<int>(SiegeStage::Assault), "the save file has a bad siege stage");
                ar.group("camp", [&] { saveCell(ar, g.camp); });
                ar.value("endsAt", g.endsAt);
                ar.value("resupplies", g.resupplies);
                ar.list("builds", g.builds, [&](SiegeBuild& b) {
                    ar.text("def", b.def);
                    ar.text("stuff", b.stuff);
                    ar.group("origin", [&] { saveCell(ar, b.origin); });
                    ar.value("rotation", b.rotation);
                    ar.require(static_cast<int>(b.rotation) <= static_cast<int>(Rot4::West), "the save file has a bad rotation");
                    ar.value("workLeft", b.workLeft);
                    ar.value("done", b.done);
                    ar.value("built", b.built);
                });
            });
        }
        ar.value("gaveUp", s.gaveUp);
        ar.group("entry", [&] { saveCell(ar, s.entry); });
        ar.value("hasTarget", s.hasTarget);
        ar.group("target", [&] { saveCell(ar, s.target); });
        ar.value("nextThink", s.nextThink);
        ar.list("members", s.members, [&](Entity& m) { ar.value(nullptr, m); });
        if (ar.sectionVersion() >= 6) {  // what it came for (docs/design/factions.md)
            ar.group("mission", [&] {
                RaidMission& m = s.mission;
                ar.value("stage", m.stage);
                ar.require(static_cast<int>(m.stage) <= static_cast<int>(MissionStage::Done), "the save file has a bad raid goal");
                ar.value("hidden", m.hidden);
                ar.value("thing", m.thing);
                ar.group("cell", [&] { saveCell(ar, m.cell); });
                ar.text("def", m.def);
                ar.value("want", m.want);
                ar.value("got", m.got);
                ar.value("at", m.at);
                ar.value("stops", m.stops);
            });
            ar.value("nerve", s.nerve);
        }
        if (ar.sectionVersion() >= 5) {  // people still in a lander
            ar.value("aboard", s.aboard);
            ar.require(s.aboard >= 0 && s.aboard <= s.started, "the save file has a bad number of raiders in the air");
        }
    });
    ar.value("nextSquad", r.nextSquad);
    if (ar.sectionVersion() >= 2) {  // F12: raids waiting for their hour
        ar.list("pending", r.pending, [&](PendingRaid& p) {
            ar.text("faction", p.faction);
            ar.value("points", p.points);
            ar.value("edge", p.edge);
            ar.value("strategy", p.strategy);
            ar.require(static_cast<int>(p.strategy) < kRaidStrategyCount, "the save file has a bad raid strategy");
            ar.value("at", p.at);
        });
    }
    ar.value("alarm", r.alarm);
    ar.value("manual", r.manual);
    ar.value("suppressed", r.suppressed);
    ar.value("hasThreat", r.hasThreat);
    ar.value("threatX", r.threatX);
    ar.value("threatY", r.threatY);
    ar.value("threatSeenAt", r.threatSeenAt);
    ar.value("hasHome", r.hasHome);
    ar.value("homeX", r.homeX);
    ar.value("homeY", r.homeY);
    ar.value("hasShelter", r.hasShelter);
    ar.group("shelter", [&] { saveCell(ar, r.shelter); });
    ar.value("nextAlarmThink", r.nextAlarmThink);
    if (ar.sectionVersion() >= 2) {
        ar.value("adaptDays", r.adaptDays);
        ar.value("nextAdaptGrowth", r.nextAdaptGrowth);
        ar.list("adaptPawns", r.adaptPawns, [&](RaidState::AdaptPawn& p) {
            ar.value("pawn", p.pawn);
            ar.value("downed", p.downed);
        });
    }
}

template <typename Ar>
void saveSquads(Ar& ar, SquadLayerState& s) {
    static const char* const kSaveSquadGroupKeys[] = {"group0", "group1", "group2", "group3", "group4",
                                                     "group5", "group6", "group7", "group8", "group9"};
    ar.value("enabled", s.enabled);
    ar.value("nextId", s.nextId);
    ar.list("squads", s.squads, [&](CommandSquad& q) {
        ar.value("id", q.id);
        ar.value("side", q.side);
        ar.list("members", q.members, [&](Entity& m) { ar.value(nullptr, m); });
        ar.value("started", q.started);
        ar.value("goal", q.goal);
        ar.value("formation", q.formation);
        ar.require(static_cast<int>(q.goal) < kSquadGoalCount && static_cast<int>(q.formation) < kFormationCount,
                   "the save file has a bad squad goal or formation");
        ar.value("spacing", q.spacing);
        ar.group("target", [&] { saveCell(ar, q.target); });
        ar.value("radius", q.radius);
        ar.value("guard", q.guard);
        ar.value("faceX", q.faceX);
        ar.value("faceY", q.faceY);
        ar.value("centreX", q.centreX);
        ar.value("centreY", q.centreY);
        ar.value("level", q.level);
        ar.value("rallyX", q.rallyX);
        ar.value("rallyY", q.rallyY);
        ar.value("mood", q.mood);
        ar.require(static_cast<int>(q.mood) <= static_cast<int>(SquadMood::FallingBack), "the save file has a bad squad mood");
        ar.value("moodSince", q.moodSince);
        ar.value("engaged", q.engaged);
        ar.value("lastContact", q.lastContact);
        ar.value("enemies", q.enemies);
        ar.value("able", q.able);
        ar.value("nextThink", q.nextThink);
        ar.list("slots", q.slots, [&](CellPos& c) { saveCell(ar, c); });
        if (ar.sectionVersion() >= 2) {
            ar.value("army", q.army);
            ar.value("against", q.against);
        }
    });
    for (size_t i = 1; i < s.groups.size(); ++i) {
        ar.list(kSaveSquadGroupKeys[i], s.groups[i], [&](Entity& e) { ar.value(nullptr, e); });
    }
}

template <typename Ar>
void saveGatherings(Ar& ar, GatheringState& s) {
    ar.value("next", s.next);
    ar.value("holidays", s.holidays);
    ar.value("weddings", s.weddings);
    ar.value("harvest", s.harvest);
    ar.value("guests", s.guests);
    ar.value("lastAt", s.lastAt);
    ar.value("lastHarvest", s.lastHarvest);
    ar.value("picked", s.picked);
    ar.value("lastHoliday", s.lastHoliday);
    ar.list("book", s.book, [&](Gathering& g) {
        ar.value("id", g.id);
        ar.text("kind", g.kind);
        ar.text("title", g.title);
        ar.value("state", g.state);
        ar.value("startAt", g.startAt);
        ar.value("until", g.until);
        ar.value("act", g.act);
        ar.value("delays", g.delays);
        ar.value("a", g.a);
        ar.value("b", g.b);
        ar.value("speaker", g.speaker);
        ar.text("guests", g.guests);
        ar.value("visit", g.visit);
        ar.value("site", g.site);
        ar.group("floor", [&] { saveCell(ar, g.floor); });
        ar.list("poles", g.poles, [&](CellPos& c) { saveCell(ar, c); });
        ar.value("polesUp", g.polesUp);
        ar.value("mealsWanted", g.mealsWanted);
        ar.value("drinksWanted", g.drinksWanted);
        ar.list("laid", g.laid, [&](GatherFood& f) {
            ar.text("def", f.def);
            ar.value("count", f.count);
            ar.value("human", f.human);
        });
        ar.value("served", g.served);
        ar.value("hungry", g.hungry);
        ar.value("taste", g.taste);
        ar.value("drunk", g.drunk);
        ar.value("wet", g.wet);
        ar.value("music", g.music);
        ar.value("fed", g.fed);
        ar.value("toasted", g.toasted);
        ar.list("came", g.came, [&](Entity& e) { ar.value(nullptr, e); });
        ar.list("places", g.places, [&](GatherPlace& p) {
            ar.value("who", p.who);
            ar.group("cell", [&] { saveCell(ar, p.cell); });
            ar.value("faceX", p.faceX);
            ar.value("faceY", p.faceY);
            ar.value("role", p.role);
            ar.value("with", p.with);
            ar.value("lead", p.lead);
            ar.require(p.role <= GatherRole::Musician, "the save file has a bad place at a gathering");
        });
        ar.text("mishap", g.mishap);
        ar.list("lines", g.lines, [&](std::string& l) { ar.text(nullptr, l); });
        ar.require(g.state <= GatherState::Clearing && g.act >= -1 && g.polesUp >= 0 && g.polesUp <= static_cast<int>(g.poles.size()) && g.id < s.next,
                   "the save file has a bad gathering");
    });
    ar.list("past", s.past, [&](PastGathering& p) {
        ar.value("id", p.id);
        ar.text("title", p.title);
        ar.text("kind", p.kind);
        ar.value("at", p.at);
        ar.value("outcome", p.outcome);
        ar.value("people", p.people);
        ar.value("guests", p.guests);
        ar.text("faction", p.faction);
        ar.list("lines", p.lines, [&](std::string& l) { ar.text(nullptr, l); });
        ar.require(p.outcome <= GatherOutcome::Great, "the save file has a bad line in the book of gatherings");
    });
}

template <typename Ar>
void saveConvoys(Ar& ar, ConvoyState& s) {
    ar.value("nextCall", s.nextCall);
    ar.list("trains", s.trains, [&](HeldTrain& t) {
        ar.value("line", t.line);
        ar.value("number", t.number);
        ar.value("outward", t.outward);
        ar.value("s", t.s);
        ar.value("speed", t.speed);
        ar.value("stopAt", t.stopAt);
        ar.value("going", t.going);
    });
    ar.list("convoys", s.convoys, [&](Convoy& c) {
        ar.value("visit", c.visit);
        ar.value("freight", c.freight);
        ar.text("faction", c.faction);
        ar.value("from", c.from);
        ar.value("to", c.to);
        ar.value("way", c.way);
        ar.value("phase", c.phase);
        ar.value("next", c.next);
        ar.value("arrives", c.arrives);
        ar.value("leader", c.leader);
        ar.value("rejoin", c.rejoin);
        ar.text("beast", c.beast);
        ar.value("worth", c.worth);
        ar.list("path", c.path, [&](CellPos& cell) { ar.group("cell", [&] { saveCell(ar, cell); }); });
        ar.value("corner", c.corner);
        ar.value("callAt", c.callAt);
        ar.list("trail", c.trail, [&](std::pair<float, float>& p) {
            ar.value("x", p.first);
            ar.value("y", p.second);
        });
        ar.value("out", c.out);
        ar.value("outX", c.outX);
        ar.value("outY", c.outY);
        ar.list("carriers", c.carriers, [&](ConvoyCarrier& k) {
            ar.value("beast", k.beast);
            ar.value("craft", k.craft);
            ar.value("car", k.car);
            ar.value("wagon", k.wagon);
            ar.value("loaded", k.loaded);
            ar.value("here", k.here);
            ar.value("gone", k.gone);
            ar.value("back", k.back);
            ar.value("x", k.x);
            ar.value("y", k.y);
            ar.value("dirX", k.dirX);
            ar.value("dirY", k.dirY);
            ar.value("rolled", k.rolled);
        });
        ar.value("haltUntil", c.haltUntil);
        ar.value("cameAt", c.cameAt);
        ar.value("hired", c.hired);
        ar.value("paid", c.paid);
        ar.value("looks", c.looks);
        ar.value("watched", c.watched);
        ar.value("saved", c.saved);
        ar.value("ambushAt", c.ambushAt);
        ar.text("robbers", c.robbers);
        ar.list("gang", c.gang, [&](Entity& e) { ar.value(nullptr, e); });
        ar.value("gangSize", c.gangSize);
        ar.value("lootSince", c.lootSince);
        ar.value("byColony", c.byColony);
        ar.value("quietSince", c.quietSince);
        ar.list("spoils", c.spoils, [&](TradeLine& l) { saveTradeLine(ar, l); });
        ar.value("line", c.line);
        ar.value("number", c.number);
        ar.value("kept", c.kept);
    });
}

template <typename Ar>
void saveAllies(Ar& ar, AllyState& s) {
    ar.value("nextId", s.nextId);
    ar.value("seenSquad", s.seenSquad);
    ar.value("nextThink", s.nextThink);
    ar.list("contingents", s.contingents, [&](Contingent& c) {
        ar.value("id", c.id);
        ar.text("faction", c.faction);
        ar.value("pay", c.pay);
        ar.value("phase", c.phase);
        ar.value("points", c.points);
        ar.value("at", c.at);
        ar.value("edge", c.edge);
        ar.value("assault", c.assault);
        ar.list("squads", c.squads, [&](uint32_t& id) { ar.value(nullptr, id); });
        ar.value("started", c.started);
        ar.value("lost", c.lost);
        ar.value("lostToYou", c.lostToYou);
        ar.value("accidents", c.accidents);
        ar.value("lastHit", c.lastHit);
        ar.value("quietSince", c.quietSince);
        ar.value("fought", c.fought);
        ar.value("broke", c.broke);
        ar.value("fetched", c.fetched);
    });
    ar.list("memory", s.memory, [&](AllyMemory& m) {
        ar.text("faction", m.faction);
        ar.value("askAgainAt", m.askAgainAt);
        ar.value("helped", m.helped);
        ar.value("lost", m.lost);
        ar.value("lostToYou", m.lostToYou);
    });
}

template <typename Ar>
void saveMounds(Ar& ar, MoundState& s) {
    ar.list("hives", s.hives, [&](MoundHive& h) {
        ar.value("hive", h.hive);
        ar.value("noise", h.noise);
        ar.group("heard", [&] { saveCell(ar, h.heard); });
        ar.value("scoutAfter", h.scoutAfter);
        ar.value("angryUntil", h.angryUntil);
    });
    ar.list("digs", s.digs, [&](MoundDig& d) {
        ar.group("cell", [&] { saveCell(ar, d.cell); });
        ar.value("due", d.due);
        ar.value("points", d.points);
    });
    ar.list("drills", s.drills, [&](MoundDrill& d) {
        ar.group("cell", [&] { saveCell(ar, d.cell); });
        ar.value("until", d.until);
    });
    ar.list("marked", s.marked, [&](Entity& m) { ar.value(nullptr, m); });
    ar.list("party", s.party, [&](Entity& m) { ar.value(nullptr, m); });
    ar.list("called", s.called, [&](Entity& m) { ar.value(nullptr, m); });
}

template <typename Ar>
void saveCommander(Ar& ar, CommanderState& s) {
    ar.value("nextId", s.nextId);
    ar.value("raidsOn", s.raidsOn);
    ar.list("without", s.without, [&](FactionId& f) { ar.value(nullptr, f); });
    ar.list("armies", s.armies, [&](Army& a) {
        ar.value("id", a.id);
        ar.value("side", a.side);
        ar.value("raid", a.raid);
        ar.value("stance", a.stance);
        ar.value("phase", a.phase);
        ar.require(static_cast<int>(a.stance) <= static_cast<int>(ArmyStance::Defend) && static_cast<int>(a.phase) <= static_cast<int>(ArmyPhase::Withdraw),
                   "the save file has a bad army");
        ar.text("style", a.style);
        ar.list("members", a.members, [&](Entity& e) { ar.value(nullptr, e); });
        ar.value("started", a.started);
        ar.group("objective", [&] { saveCell(ar, a.objective); });
        ar.value("frontX", a.frontX);
        ar.value("frontY", a.frontY);
        ar.value("rallyX", a.rallyX);
        ar.value("rallyY", a.rallyY);
        ar.value("phaseSince", a.phaseSince);
        ar.value("contactAt", a.contactAt);
        ar.value("lastContact", a.lastContact);
        ar.value("lastSent", a.lastSent);
        ar.value("probed", a.probed);
        ar.value("beaten", a.beaten);
        if (ar.sectionVersion() >= 2) {
            ar.value("tries", a.tries);
        }
        ar.value("nextThink", a.nextThink);
        ar.list("groups", a.groups, [&](ArmyGroup& g) {
            ar.value("squad", g.squad);
            ar.value("job", g.job);
            ar.value("task", g.task);
            ar.require(static_cast<int>(g.job) < kArmyJobCount && static_cast<int>(g.task) < kArmyTaskCount, "the save file has a bad army group");
            ar.value("taskSince", g.taskSince);
            ar.value("bearing", g.bearing);
            ar.value("at", g.at);
            ar.value("helps", g.helps);
            ar.group("cell", [&] { saveCell(ar, g.cell); });
        });
    });
    if (ar.sectionVersion() < 2) {
        return;
    }
    // What the factions know of the map (WarMemory.h).
    const auto spots = [&](std::vector<WarSpot>& list) {
        ar.list("spots", list, [&](WarSpot& w) {
            ar.value("kind", w.kind);
            ar.require(static_cast<int>(w.kind) <= static_cast<int>(WarSpotKind::Fallen), "the save file has a bad war memory");
            ar.value("x", w.x);
            ar.value("y", w.y);
            ar.value("weight", w.weight);
            ar.value("at", w.at);
        });
    };
    ar.value("planning", s.planning);
    ar.list("memories", s.memories, [&](WarMemory& m) {
        ar.text("faction", m.faction);
        spots(m.spots);
        ar.value("people", m.people);
        ar.value("raids", m.raids);
        ar.value("beaten", m.beaten);
        ar.value("lesson", m.lesson);
        ar.require(static_cast<int>(m.lesson) < kWarLessonCount, "the save file has a bad war memory");
        ar.value("scoutedAt", m.scoutedAt);
        ar.value("lastRaid", m.lastRaid);
    });
    ar.list("notes", s.notes, [&](RaidNotes& n) {
        ar.value("raid", n.raid);
        ar.text("faction", n.faction);
        ar.value("scouts", n.scouts);
        ar.value("told", n.told);
        ar.value("done", n.done);
        ar.value("started", n.started);
        ar.value("people", n.people);
        ar.value("guns", n.guns);
        ar.group("entry", [&] { saveCell(ar, n.entry); });
        ar.group("target", [&] { saveCell(ar, n.target); });
        spots(n.spots);
        ar.list("fallen", n.fallen, [&](Entity& e) { ar.value(nullptr, e); });
    });
}

template <typename Ar>
void saveTrade(Ar& ar, TradeState& t) {
    ar.value("nextVisit", t.nextVisit);
    ar.value("lastDrift", t.lastDrift);
    ar.list("standings", t.standings, [&](Standing& s) {
        ar.text("faction", s.faction);
        ar.value("goodwill", s.goodwill);
        ar.require(std::isfinite(s.goodwill), "the save file has an impossible goodwill");
    });
    ar.list("visits", t.visits, [&](Visit& v) {
        ar.value("id", v.id);
        const bool settlements = ar.sectionVersion() >= 2;  // W6: a settlement's people on its map
        ar.value("kind", v.kind);
        ar.require(static_cast<int>(v.kind) <= static_cast<int>(settlements ? VisitKind::Convoy : VisitKind::Orbital),
                   "the save file has a bad visit kind");
        ar.value("phase", v.phase);
        ar.require(static_cast<int>(v.phase) <= static_cast<int>(settlements ? VisitPhase::Defending : VisitPhase::Leaving),
                   "the save file has a bad visit phase");
        ar.text("faction", v.faction);
        ar.text("traderKind", v.traderKind);
        ar.value("side", v.side);
        ar.value("arrivedAt", v.arrivedAt);
        ar.value("leaveAt", v.leaveAt);
        ar.value("nextWander", v.nextWander);
        ar.group("entry", [&] { saveCell(ar, v.entry); });
        ar.group("spot", [&] { saveCell(ar, v.spot); });
        ar.value("silver", v.silver);
        ar.value("started", v.started);
        ar.value("trader", v.trader);
        ar.list("stock", v.stock, [&](TradeLine& l) { saveTradeLine(ar, l); });
        ar.list("members", v.members, [&](Entity& m) { ar.value(nullptr, m); });
        if (settlements) {
            ar.value("restockAt", v.restockAt);
            ar.value("range", v.range);
        }
    });
}

// ---- Sections (format 20 on) -----------------------------------------------------------------

// A thing's part as saved in a section: the thing's id, then the part.
template <typename T>
struct SaveTagged {
    uint32_t id = 0;
    T value;
};

// One kind of part of things, as a list of (thing id, part) for every thing that has it, in id
// order, named like the part (the JSON dump of formats 6 to 19 used the same names on each thing). Reading puts each back on the thing the "things" section made with that id.
template <typename Ar, typename T, typename F>
void saveParts(Ar& ar, const char* name, std::vector<SaveEntity>& entities, std::optional<T> SaveEntity::*part, F fn) {
    std::vector<SaveTagged<T>> items;
    if constexpr (!Ar::kReading) {
        for (const SaveEntity& e : entities) {
            if (e.*part) {
                items.push_back(SaveTagged<T>{e.id, *(e.*part)});
            }
        }
    }
    ar.list(name, items, [&](SaveTagged<T>& item) {
        ar.value("id", item.id);
        fn(item.value);
    });
    if constexpr (Ar::kReading) {
        for (SaveTagged<T>& item : items) {
            const auto at = std::lower_bound(entities.begin(), entities.end(), item.id,
                                             [](const SaveEntity& e, uint32_t id) { return e.id < id; });
            if (at == entities.end() || at->id != item.id || (*at).*part) {
                ar.require(false, "the save file gives a part to a thing that isn't there");
                return;
            }
            (*at).*part = std::move(item.value);
        }
    }
}

template <typename Ar>
void saveThingsSection(Ar& ar, SaveData& d) {
    ar.list("freeIds", d.freeIds, [&](uint32_t& id) { ar.value(nullptr, id); });
    ar.list("entities", d.entities, [&](SaveEntity& e) {
        ar.value("id", e.id);
        ar.optional("thing", e.thing, [&](SaveThing& t) { saveThingPart(ar, t); });
        ar.optional("position", e.position, [&](Position& p) { savePositionPart(ar, p); });
        ar.optional("footprint", e.footprint, [&](Footprint& f) { saveFootprintPart(ar, f); });
        ar.optional("stackCount", e.stack, [&](StackCount& s) { saveStackPart(ar, s); });
        ar.optional("hitPoints", e.hitPoints, [&](HitPoints& hp) { saveHitPointsPart(ar, hp); });
    });
    for (size_t i = 1; i < d.entities.size(); ++i) {
        ar.require(d.entities[i - 1].id < d.entities[i].id, "the save file's things are out of order");
    }
}

template <typename Ar>
void saveCommandsSection(Ar& ar, SaveData& d) {
    SaveCommandNames names;
    if constexpr (!Ar::kReading) {
        names.indexOfType.assign(std::variant_size_v<Command>, UINT16_MAX);
        const auto see = [&](const Command& command) {
            uint16_t& index = names.indexOfType[command.index()];
            if (index == UINT16_MAX) {
                index = static_cast<uint16_t>(names.names.size());
                names.names.push_back(commandName(command));
            }
        };
        for (const SavePending& p : d.pending) {
            see(p.command);
        }
        for (const LoggedCommand& logged : d.commandLog) {
            see(logged.command);
        }
    }
    ar.list("commandNames", names.names, [&](std::string& name) { ar.text(nullptr, name); });
    if constexpr (Ar::kReading) {
        for (const std::string& name : names.names) {
            Command blank;
            if (!commandFromName(name, blank)) {
                ar.fail("this save has a command this version of the game doesn't know ('" + name +
                        "'), so it was made by a newer version");
                return;
            }
            names.blanks.push_back(std::move(blank));
        }
    }
    ar.value("submitted", d.submitted);
    ar.list("pending", d.pending, [&](SavePending& p) {
        ar.value("id", p.id);
        saveCommand(ar, p.command, &names);
    });
    ar.list("commandLog", d.commandLog, [&](LoggedCommand& logged) {
        ar.value("step", logged.step);
        saveCommand(ar, logged.command, &names);
    });
    ar.list("checkpoints", d.checkpoints, [&](Checkpoint& c) {
        ar.value("step", c.step);
        ar.value("hash", c.hash);
    });
}

// Every section, in the order they are written and read (a section of parts comes after
// "things"). Each has its own version: a task that changes what a section holds bumps that
// number and reads the old layout with `if (ar.sectionVersion() >= 2)`; a task that adds new
// state adds its own section at the end. A file without a section loads it as empty, which is
// how saves from before a section existed load. See docs/design/saves.md.
template <typename Ar>
void saveDepartmentsSection(Ar& ar, SaveData& d) {
    DepartmentsSaved& all = d.departments;
    ar.value("nextId", all.nextId);
    ar.value("peak", all.peak);
    ar.value("placing", all.placing);
    ar.list("departments", all.departments, [&](Department& p) {
        ar.value("id", p.id);
        ar.text("name", p.name);
        ar.text("preset", p.preset);
        ar.list("work", p.work, [&](DepartmentWork& w) {
            ar.text("workType", w.workType);
            ar.value("priority", w.priority);
            ar.require(w.priority >= 1 && w.priority <= JobSystem::kMaxPriority, "the save file has a bad department work priority");
        });
        ar.value("helps", p.helps);
        std::vector<ScheduleKind> hours(p.hours.begin(), p.hours.end());
        ar.list("hours", hours, [&](ScheduleKind& kind) {
            ar.value(nullptr, kind);
            ar.require(kind <= ScheduleKind::Sleep, "the save file has a bad schedule kind");
        });
        ar.require(hours.size() == p.hours.size(), "a department's day in the save file is not 24 hours");
        if (hours.size() == p.hours.size()) {
            std::copy(hours.begin(), hours.end(), p.hours.begin());
        }
        ar.value("shifts", p.shifts);
        ar.value("area", p.area);
        ar.value("outfit", p.outfit);
        ar.text("drugPolicy", p.drugPolicy);
        ar.value("joins", p.joins);
        ar.text("skill", p.skill);
        ar.value("minLevel", p.minLevel);
        ar.value("share", p.share);
        ar.value("head", p.head);
        ar.value("headChosen", p.headChosen);
        std::vector<DepartmentHour> day(p.day.begin(), p.day.end());
        ar.list("day", day, [&](DepartmentHour& t) {
            ar.value("working", t.working);
            ar.value("idle", t.idle);
            ar.value("off", t.off);
            ar.value("unable", t.unable);
        });
        ar.require(day.size() == p.day.size(), "a department's tally in the save file is not 24 hours");
        if (day.size() == p.day.size()) {
            std::copy(day.begin(), day.end(), p.day.begin());
        }
        ar.value("lead", p.lead);
        ar.value("cost", p.cost);
    });
    ar.list("members", all.members, [&](std::pair<Entity, DepartmentMember>& m) {
        ar.value("pawn", m.first);
        ar.value("department", m.second.department);
        ar.value("shift", m.second.shift);
        ar.value("own", m.second.own);
        ar.text("first", m.second.first);
        ar.text("second", m.second.second);
    });
    ar.value("assignNew", all.assignNew);
    ar.value("knowsPeople", all.knowsPeople);
    ar.list("ratios", all.ratios, [&](std::pair<std::string, int>& r) {
        ar.text("role", r.first);
        ar.value("percent", r.second);
        ar.require(r.second >= 0 && r.second <= 10000, "the save file has a bad role ratio");
    });
    ar.list("known", all.known, [&](Entity& e) { ar.value(nullptr, e); });
    ar.list("byHand", all.byHand, [&](Entity& e) { ar.value(nullptr, e); });
    ar.list("undo", all.undo, [&](AssignUndo& u) {
        ar.value("pawn", u.pawn);
        ar.list("before", u.before, [&](uint8_t& p) { ar.value(nullptr, p); });
        ar.list("after", u.after, [&](uint8_t& p) { ar.value(nullptr, p); });
        ar.require(u.before.size() == u.after.size(), "the save file has a bad auto assign undo");
        ar.value("departmentBefore", u.departmentBefore);
        ar.value("department", u.department);
        ar.value("shift", u.shift);
        ar.value("own", u.own);
        ar.text("first", u.first);
        ar.text("second", u.second);
        ar.value("byHand", u.byHand);
    });
    ar.value("nextStockOrder", d.nextStockOrder);
    ar.list("stockOrders", d.stockOrders, [&](SaveData::SavedStockOrder& s) {
        ar.value("id", s.order.id);
        ar.text("item", s.item);
        ar.value("amount", s.order.amount);
        ar.value("perTen", s.order.perTen);
        ar.value("paused", s.order.paused);
        ar.value("state", s.order.state);
        ar.text("about", s.about);
        ar.value("nextCheck", s.order.nextCheck);
        ar.list("benches", s.benches, [&](Entity& e) { ar.value(nullptr, e); });
        ar.list("bills", s.bills, [&](uint32_t& id) { ar.value(nullptr, id); });
        ar.require(s.benches.size() == s.bills.size(), "a stock order's bills in the save file don't match");
    });
}

template <typename Ar>
void saveSections(Ar& ar, SaveData& d) {
    ar.section("sim", 1, [&] {
        ar.text("simVersion", d.simVersion);
        ar.value("defsHash", d.defsHash);
        ar.group("settings", [&] { saveSettings(ar, d.settings); });
        ar.value("seconds", d.seconds);
        ar.value("rngState", d.rngState);
        ar.value("rngIncrement", d.rngIncrement);
        ar.value("groundHash", d.groundHash);
        ar.optional("stockpile", d.stockpile, [&](CellPos& c) { saveCell(ar, c); });
        ar.list("haulers", d.haulers, [&](uint32_t& id) { ar.value(nullptr, id); });
        ar.value("hauls", d.hauls);
        ar.value("failedJobs", d.failedJobs);
        ar.value("repaths", d.repaths);
        ar.list("setupErrors", d.setupErrors, [&](std::string& s) { ar.text(nullptr, s); });
    });
    ar.section("commands", 18, [&] { saveCommandsSection(ar, d); });
    ar.section("things", 1, [&] { saveThingsSection(ar, d); });
    std::vector<SaveEntity>& e = d.entities;
    ar.section("movement", 3, [&] {
        saveParts(ar, "mover", e, &SaveEntity::mover, [&](Mover& m) { saveMoverPart(ar, m, std::nullopt); });
    });
    ar.section("jobs", 1, [&] {
        saveParts(ar, "worker", e, &SaveEntity::worker, [&](SaveWorker& w) { saveWorkerPart(ar, w); });
        saveParts(ar, "work", e, &SaveEntity::work, [&](SaveWorkSettings& w) { saveWorkPart(ar, w); });
        saveParts(ar, "carrying", e, &SaveEntity::carrying, [&](Carrying& c) { saveCarryingPart(ar, c); });
    });
    ar.section("colonists", 4, [&] {
        saveParts(ar, "colonist", e, &SaveEntity::colonist, [&](Colonist& c) { saveColonistPart(ar, c); });
    });
    ar.section("health", 9, [&] {
        saveParts(ar, "health", e, &SaveEntity::health, [&](SaveHealth& h) { saveHealthPart(ar, h); });
    });
    ar.section("control", 1, [&] {
        std::vector<uint32_t> controlled;
        for (const SaveEntity& thing : e) {
            if (thing.playerControlled) {
                controlled.push_back(thing.id);
            }
        }
        ar.list("playerControlled", controlled, [&](uint32_t& id) { ar.value(nullptr, id); });
        if constexpr (Ar::kReading) {
            for (const uint32_t id : controlled) {
                const auto at = std::lower_bound(e.begin(), e.end(), id, [](const SaveEntity& t, uint32_t i) { return t.id < i; });
                ar.require(at != e.end() && at->id == id, "the save file gives a part to a thing that isn't there");
                if (at != e.end() && at->id == id) {
                    at->playerControlled = true;
                }
            }
        }
    });
    ar.section("needs", 2, [&] {
        saveParts(ar, "needs", e, &SaveEntity::needs, [&](Needs& n) { saveNeedsPart(ar, n); });
        saveParts(ar, "schedule", e, &SaveEntity::schedule, [&](Schedule& s) { saveSchedulePart(ar, s); });
        saveParts(ar, "bed", e, &SaveEntity::bed, [&](Bed& b) { saveBedPart(ar, b); });
    });
    ar.section("bills", 4, [&] {
        saveParts(ar, "bills", e, &SaveEntity::bills, [&](SaveBillList& list) { saveBillsPart(ar, list); });
    });
    ar.section("construction", 2, [&] {
        saveParts(ar, "site", e, &SaveEntity::site, [&](SaveSite& s) { saveSitePart(ar, s); });
        saveParts(ar, "builtOf", e, &SaveEntity::builtOf, [&](std::string& stuff) { ar.text("stuff", stuff); });
        saveParts(ar, "marked", e, &SaveEntity::marked, [&](SaveMark&) {});
    });
    ar.section("mood", 1, [&] {
        saveParts(ar, "mood", e, &SaveEntity::mood, [&](Mood& m) { saveMoodPart(ar, m); });
    });
    ar.section("combat", 10, [&] {
        saveParts(ar, "posture", e, &SaveEntity::posture, [&](Posture& p) { savePosturePart(ar, p); });
        saveParts(ar, "gear", e, &SaveEntity::gear, [&](Gear& g) { saveGearPart(ar, g); });
        saveParts(ar, "equippedBy", e, &SaveEntity::equippedBy, [&](EquippedBy& b) { saveEquippedByPart(ar, b); });
        saveParts(ar, "shooter", e, &SaveEntity::shooter, [&](Shooter& sh) { saveShooterPart(ar, sh); });
        saveParts(ar, "projectile", e, &SaveEntity::projectile, [&](SaveProjectile& sp) { saveProjectilePart(ar, sp); });
        saveParts(ar, "magazine", e, &SaveEntity::magazine, [&](Magazine& m) { saveMagazinePart(ar, m); });
        if (ar.sectionVersion() >= 10) {  // launchers' ammo
            saveParts(ar, "weaponAmmo", e, &SaveEntity::weaponAmmo, [&](WeaponAmmo& a) { ar.value("left", a.left); });
        }
        if (ar.sectionVersion() >= 3) {  // AN1
            saveParts(ar, "staggered", e, &SaveEntity::staggered, [&](Staggered& s) { saveStaggeredPart(ar, s); });
        }
        if (ar.sectionVersion() >= 4) {  // poise (part C)
            saveParts(ar, "poise", e, &SaveEntity::poise, [&](Poise& p) { savePoisePart(ar, p); });
        }
    });
    ar.section("punted", 1, [&] {  // crawlers a blast threw, lying still a moment
        saveParts(ar, "punted", e, &SaveEntity::punted, [&](BlastPunted& p) { savePuntedPart(ar, p); });
    });
    ar.section("hunters", 1, [&] {
        saveParts(ar, "hunter", e, &SaveEntity::hunter, [&](Hunter& p) { saveHunterPart(ar, p); });
    });
    ar.section("doors", 2, [&] {
        saveParts(ar, "door", e, &SaveEntity::door, [&](Door& door) { saveDoorPart(ar, door); });
    });
    ar.section("fighters", 10, [&] {
        saveParts(ar, "faction", e, &SaveEntity::faction, [&](Faction& f) { saveFactionPart(ar, f); });
        saveParts(ar, "fighter", e, &SaveEntity::fighter, [&](Fighter& f) { saveFighterPart(ar, f); });
        if (ar.sectionVersion() >= 7) {  // the remnant reaper's pounce
            saveParts(ar, "pounce", e, &SaveEntity::pounce, [&](Pounce& p) { savePouncePart(ar, p); });
        }
        if (ar.sectionVersion() >= 8) {  // the hunter-killer drone's fuse
            saveParts(ar, "suicide", e, &SaveEntity::suicide, [&](Suicide& s) { saveSuicidePart(ar, s); });
        }
    });
    ar.section("looks", 5, [&] {
        saveParts(ar, "looks", e, &SaveEntity::looks, [&](PawnLooks& l) { saveLooksPart(ar, l); });
    });
    ar.section("paths", 3, [&] { savePaths(ar, d.paths); });
    ar.section("zones", 1, [&] {
        ar.value("nextZoneId", d.nextZoneId);
        ar.list("zones", d.zones, [&](SaveZone& z) { saveZone(ar, z); });
    });
    ar.section("plants", 3, [&] { savePlants(ar, d.plants); });
    ar.section("mining", 2, [&] {
        d.hasRock = true;
        saveMineables(ar, d.mineables);
        saveDesignations(ar, d.designations);
    });
    ar.section("power", 1, [&] {
        saveParts(ar, "power", e, &SaveEntity::power, [&](PowerPart& part) { savePowerPart(ar, part); });
    });
    ar.section("recreation", 2, [&] {
        saveParts(ar, "joy", e, &SaveEntity::joy, [&](SaveJoy& j) { saveJoyPart(ar, j); });
    });
    ar.section("research", 1, [&] { saveResearch(ar, d.research); });
    ar.section("ship", 1, [&] { saveShip(ar, d.ship); });
    ar.section("starship", 1, [&] { saveStarship(ar, d.starship); });
    ar.section("medicine", 2, [&] {
        saveParts(ar, "medical", e, &SaveEntity::medical, [&](MedicalSettings& m) {
            ar.value("care", m.care);
            ar.require(static_cast<int>(m.care) <= static_cast<int>(MedicalCare::Best), "the save file has a bad medical care setting");
        });
        if (ar.sectionVersion() >= 2) {
            saveParts(ar, "operations", e, &SaveEntity::operations, [&](SaveOperations& ops) {
                ar.value("nextId", ops.nextId);
                ar.list("list", ops.list, [&](SaveOperation& op) {
                    ar.value("id", op.id);
                    ar.text("recipe", op.recipe);
                    ar.value("part", op.part);
                    ar.require(op.id > 0 && op.id < ops.nextId, "the save file has an operation with a bad number");
                });
            });
        }
    });
    ar.section("talents", 4, [&] { saveTalents(ar, d); });
    ar.section("drugs", 2, [&] { saveDrugs(ar, d); });
    ar.section("roomstats", 3, [&] { saveRoomStatsSection(ar, d); });
    ar.section("terrain", 3, [&] {
        ar.list("dried", d.driedCells, [&](uint32_t& cell) { ar.value(nullptr, cell); });
        if (ar.sectionVersion() >= 2) {
            ar.list("levelCells", d.levelled.cells, [&](uint32_t& cell) { ar.value(nullptr, cell); });
            ar.list("levelBases", d.levelled.cellBaseCm, [&](int32_t& cm) { ar.value(nullptr, cm); });
            ar.list("levelCorners", d.levelled.corners, [&](uint32_t& corner) { ar.value(nullptr, corner); });
            ar.list("levelHeights", d.levelled.cornerCm, [&](int32_t& cm) { ar.value(nullptr, cm); });
        }
        if (ar.sectionVersion() >= 3) {
            ar.list("earthCorners", d.earth.corners, [&](uint32_t& corner) { ar.value(nullptr, corner); });
            ar.list("earthTargets", d.earth.targetCm, [&](int32_t& cm) { ar.value(nullptr, cm); });
        }
    });
    ar.section("animals", 5, [&] {
        ar.value("wildAnimals", d.wildAnimals);
        ar.value("populated", d.animals.populated);
        ar.value("percent", d.animals.percent);
        ar.value("rngState", d.animals.rngState);
        ar.value("rngIncrement", d.animals.rngIncrement);
        ar.value("nextHerd", d.animals.nextHerd);
        ar.value("over", d.animals.over);
        ar.value("arrived", d.animals.stats.arrived);
        ar.value("left", d.animals.stats.left);
        ar.value("grazed", d.animals.stats.grazed);
        ar.value("cleared", d.animals.stats.cleared);
        if (ar.sectionVersion() >= 2) {  // N5
            ar.value("manhunters", d.animals.stats.manhunters);
            ar.value("revenges", d.animals.stats.revenges);
            ar.value("hunts", d.animals.stats.hunts);
            ar.value("kills", d.animals.stats.kills);
            ar.value("meals", d.animals.stats.meals);
            ar.value("scares", d.animals.stats.scares);
        }
        if (ar.sectionVersion() >= 4) {  // animal ways
            ar.value("drinks", d.animals.stats.drinks);
            ar.value("alerts", d.animals.stats.alerts);
            ar.value("shied", d.animals.stats.shied);
            ar.value("stalks", d.animals.stats.stalks);
            ar.value("packHunts", d.animals.stats.packHunts);
            ar.value("fireFlights", d.animals.stats.fireFlights);
        }
        if (ar.sectionVersion() >= 5) {  // wildlife
            ar.value("born", d.animals.stats.born);
            ar.value("treks", d.animals.stats.treks);
            ar.value("scavenged", d.animals.stats.scavenged);
            ar.value("crops", d.animals.stats.crops);
            ar.value("cropDay", d.animals.cropDay);
            ar.value("cropsEaten", d.animals.cropsEaten);
            ar.list("unrest", d.animals.unrest, [&](uint16_t& u) { ar.value(nullptr, u); });
        }
        ar.require(d.wildAnimals >= 0 && d.animals.percent >= 0, "the save file has a bad wild animal density");
        saveParts(ar, "animal", e, &SaveEntity::animal, [&](Animal& a) { saveAnimalPart(ar, a); });
    });
    ar.section("husbandry", 5, [&] {
        ar.value("nextZone", d.husbandry.nextZone);
        ar.list("zones", d.husbandry.zones, [&](AnimalZone& z) {
            ar.value("id", z.id);
            ar.list("cells", z.cells, [&](CellPos& c) { saveCell(ar, c); });
            if (ar.sectionVersion() >= 2) {
                ar.value("breedingOff", z.breedingOff);
            }
        });
        ar.value("tamed", d.husbandry.stats.tamed);
        ar.value("tameFailed", d.husbandry.stats.tameFailed);
        ar.value("trainingSteps", d.husbandry.stats.trainingSteps);
        ar.value("trainingFailed", d.husbandry.stats.trainingFailed);
        ar.value("slaughtered", d.husbandry.stats.slaughtered);
        ar.value("fed", d.husbandry.stats.fed);
        ar.value("starved", d.husbandry.stats.starved);
        if (ar.sectionVersion() >= 2) {
            ar.value("hunted", d.husbandry.stats.hunted);
        }
        saveParts(ar, "care", e, &SaveEntity::care, [&](AnimalCare& c) { saveCarePart(ar, c); });
    });
    ar.section("farming", 1, [&] {
        ar.value("nextZone", d.farming.nextZone);
        ar.list("zones", d.farming.zones, [&](FarmingSaved::Zone& z) {
            ar.value("id", z.id);
            ar.text("crop", z.crop);
            ar.list("cells", z.cells, [&](CellPos& c) { saveCell(ar, c); });
        });
        ar.value("sown", d.farming.stats.sown);
        ar.value("harvested", d.farming.stats.harvested);
        ar.value("frostKilled", d.farming.stats.frostKilled);
        ar.value("heatKilled", d.farming.stats.heatKilled);
    });
    ar.section("temperature", 1, [&] {
        ar.list("roomTemperatures", d.roomTemperatures, [&](RoomTemperature& t) {
            ar.group("anchor", [&] { saveCell(ar, t.anchor); });
            ar.value("celsius", t.celsius);
            ar.require(t.celsius > -500.0f && t.celsius < 1000.0f, "the save file has an impossible room temperature");
        });
    });
    ar.section("thermostats", 1, [&] {
        ar.list("thermostats", d.thermostats, [&](Thermostat& t) {
            ar.value("building", t.building);
            ar.value("celsius", t.celsius);
        });
    });
    ar.section("raids", 6, [&] {
        saveRaids(ar, d.raids);
        saveParts(ar, "defense", e, &SaveEntity::defense, [&](DefensePlan& p) {
            ar.value("role", p.role);
            ar.require(static_cast<int>(p.role) <= static_cast<int>(DefenseRole::Firefighter), "the save file has a bad defense role");
            ar.value("hasSpot", p.hasSpot);
            ar.group("spot", [&] { saveCell(ar, p.spot); });
        });
        saveParts(ar, "raider", e, &SaveEntity::raider, [&](Raider& r) {
            ar.value("squad", r.squad);
            ar.text("kind", r.kind);
            if (ar.sectionVersion() >= 2) {  // F12
                ar.value("goalThing", r.goalThing);
                ar.value("loot", r.loot);
                ar.value("sparesDowned", r.sparesDowned);
            }
            if (ar.sectionVersion() >= 4) {  // real-time combat: cornered raiders
                ar.value("cornered", r.cornered);
            }
            if (ar.sectionVersion() >= 6) {
                ar.value("frenzied", r.frenzied);
                ar.value("busySince", r.busySince);
            }
        });
        if (ar.sectionVersion() >= 2) {
            saveParts(ar, "kidnapped", e, &SaveEntity::kidnapped, [&](Kidnapped& k) { ar.value("by", k.by); });
        }
    });
    ar.section("spoilage", 1, [&] {
        ar.value("rngState", d.spoilageState.rngState);
        ar.value("rngIncrement", d.spoilageState.rngIncrement);
        saveParts(ar, "spoilage", e, &SaveEntity::spoilage, [&](SaveSpoilage& s) {
            ar.value("rot", s.rot);
            ar.value("decay", s.decay);
            ar.value("poisoned", s.poisoned);
            ar.list("ingredients", s.ingredients, [&](std::string& name) { ar.text(nullptr, name); });
            ar.require(s.rot >= 0.0f && s.rot < 1.0f && s.decay >= 0.0f && s.decay < 1.0f, "the save file has an impossible rot or wear");
        });
    });
    ar.section("corpses", 1, [&] {  // dead bodies' rot (docs/design/spoilage.md "Corpses")
        saveParts(ar, "corpse", e, &SaveEntity::corpse, [&](CorpseRot& c) {
            ar.value("days", c.days);
            ar.require(c.days >= 0.0f && c.days <= 1000.0f, "the save file has an impossible corpse rot");
        });
    });
    ar.section("gait", 1, [&] {  // walk, run, sprint and the breather after a sprint (docs/design/gait.md)
        saveParts(ar, "gait", e, &SaveEntity::gait, [&](GaitState& g) {
            ar.value("chosen", g.chosen);
            ar.value("winded", g.winded);
            ar.value("sprintSteps", g.sprintSteps);
            ar.value("pauseSteps", g.pauseSteps);
            ar.value("breathUntil", g.breathUntil);
            ar.require(static_cast<uint8_t>(g.chosen) < kGaitCount && g.sprintSteps >= 0, "the save file has an impossible gait");
        });
    });
    ar.section("melee", 17, [&] {
        saveParts(ar, "melee", e, &SaveEntity::melee, [&](Melee& m) { saveMeleePart(ar, m); });
        if (ar.sectionVersion() >= 8) {  // Elden Ring style stamina and poise (souls-combat.md)
            saveParts(ar, "stamina", e, &SaveEntity::stamina, [&](Stamina& st) {
                ar.value("value", st.value);
                ar.value("lastUse", st.lastUse);
                ar.require(st.value >= -1.0f && st.value <= 1.0e4f, "the save file has an impossible stamina");
            });
            saveParts(ar, "poiseMeter", e, &SaveEntity::poiseMeter, [&](PoiseMeter& p) {
                ar.value("value", p.value);
                ar.value("lastHit", p.lastHit);
                ar.value("lastBreak", p.lastBreak);
                ar.value("knockdownImmuneUntil", p.knockdownImmuneUntil);
                if (ar.sectionVersion() >= 10) {
                    ar.value("immuneUntil", p.immuneUntil);
                }
                ar.require(p.value >= -1.0f && p.value <= 1.0e5f, "the save file has an impossible poise meter");
            });
        }
    });
    ar.section("social", 5, [&] {
        saveParts(ar, "social", e, &SaveEntity::social,
                  [&](Social& social) { saveSocialPart(ar, social, ar.sectionVersion() >= 2, ar.sectionVersion() >= 4, ar.sectionVersion() >= 5); });
        saveParts(ar, "fight", e, &SaveEntity::socialFight, [&](SocialFight& f) { saveSocialFightPart(ar, f); });
        if (ar.sectionVersion() >= 2) {
            saveParts(ar, "lovin", e, &SaveEntity::lovin, [&](Lovin& l) { saveLovinPart(ar, l); });
        }
        if (ar.sectionVersion() >= 3) {  // AN1
            saveParts(ar, "talking", e, &SaveEntity::talking, [&](SaveTalking& t) { saveTalkingPart(ar, t); });
        }
        if (ar.sectionVersion() >= 4) {  // kisses (sneed 2026-12-04)
            saveParts(ar, "kiss", e, &SaveEntity::kissDate, [&](KissDate& k) { saveKissDatePart(ar, k); });
        }
        if (ar.sectionVersion() >= 5) {
            saveParts(ar, "concubineAsk", e, &SaveEntity::concubineAsk, [&](ConcubineAsk& a) {
                ar.value("other", a.other);
                ar.value("until", a.until);
                ar.value("nextMove", a.nextMove);
            });
        }
    });
    ar.section("apparel", 7, [&] {
        saveParts(ar, "apparel", e, &SaveEntity::apparel, [&](SaveApparel& a) { saveApparelPart(ar, a); });
        ar.value("nextOutfitId", d.nextOutfitId);
        ar.list("outfits", d.outfits, [&](OutfitPolicy& o) { saveOutfitPolicy(ar, o); });
    });
    ar.section("weapons", 2, [&] {
        saveParts(ar, "stowed", e, &SaveEntity::stowed, [&](std::vector<Entity>& items) { saveStowedPart(ar, items); });
        saveParts(ar, "switch", e, &SaveEntity::weaponSwitch, [&](WeaponSwitch& w) { saveWeaponSwitchPart(ar, w); });
        if (ar.sectionVersion() >= 2) {  // dual wielding (sneed 2026-12-08)
            saveParts(ar, "offhand", e, &SaveEntity::offhand, [&](Entity& item) { ar.value("item", item); });
        }
    });
    ar.section("inventory", 1, [&] {
        saveParts(ar, "bag", e, &SaveEntity::inventory, [&](std::vector<Entity>& items) { saveStowedPart(ar, items); });
    });
    ar.section("feel", 1, [&] {
        saveParts(ar, "kick", e, &SaveEntity::kick, [&](RecoilKick& k) { saveKickPart(ar, k); });
        saveParts(ar, "roll", e, &SaveEntity::roll, [&](DodgeRoll& r) { saveRollPart(ar, r); });
    });
    ar.section("motion", 3, [&] {
        saveParts(ar, "motion", e, &SaveEntity::motion, [&](SaveMotion& m) { saveMotionPart(ar, m); });
    });
    ar.section("weather", 1, [&] {
        d.hasWeather = true;
        saveWeather(ar, d.weather);
    });
    ar.section("explosives", 3, [&] {
        saveParts(ar, "belt", e, &SaveEntity::belt, [&](SaveBelt& b) { saveBeltPart(ar, b); });
        saveParts(ar, "thrower", e, &SaveEntity::thrower, [&](SaveThrower& t) { saveThrowerPart(ar, t); });
        saveParts(ar, "grenade", e, &SaveEntity::grenade, [&](SaveGrenade& g) { saveGrenadePart(ar, g); });
        saveParts(ar, "knockedDown", e, &SaveEntity::knocked, [&](KnockedDown& k) { saveKnockedPart(ar, k); });
    });
    ar.section("breeding", 3, [&] {
        ar.value("matings", d.breeding.matings);
        ar.value("pregnancies", d.breeding.pregnancies);
        ar.value("born", d.breeding.born);
        ar.value("eggsLaid", d.breeding.eggsLaid);
        ar.value("hatched", d.breeding.hatched);
        ar.value("milked", d.breeding.milked);
        ar.value("sheared", d.breeding.sheared);
        saveParts(ar, "breed", e, &SaveEntity::breed, [&](AnimalBreed& b) { saveBreedPart(ar, b); });
        saveParts(ar, "hatching", e, &SaveEntity::hatching, [&](Hatching& h) { saveHatchingPart(ar, h); });
        if (ar.sectionVersion() >= 3) {
            saveParts(ar, "young", e, &SaveEntity::young, [&](Young& y) { saveYoungPart(ar, y); });
        }
    });
    ar.section("defense", 2, [&] {
        saveParts(ar, "turret", e, &SaveEntity::turret, [&](Turret& t) { saveTurretPart(ar, t); });
        saveParts(ar, "trap", e, &SaveEntity::trap, [&](Trap& t) { saveTrapPart(ar, t); });
    });
    ar.section("artillery", 1, [&] {
        saveParts(ar, "artillery", e, &SaveEntity::artillery, [&](Artillery& a) { saveArtilleryPart(ar, a); });
        saveParts(ar, "shell", e, &SaveEntity::shell, [&](SaveShell& s) { saveShellPart(ar, s); });
    });
    ar.section("narrator", 4, [&] {
        d.hasNarrator = true;
        NarratorState& n = d.narrator;
        ar.text("narrator", n.narrator);
        ar.text("difficulty", n.difficulty);
        ar.value("rngState", n.rngState);
        ar.value("rngIncrement", n.rngIncrement);
        if (ar.sectionVersion() < 2) {  // the cycle older games planned their raids by: the clocks start anew
            int64_t cycleStart = 0;
            std::vector<int64_t> threats;
            ar.value("cycleStart", cycleStart);
            ar.list("threats", threats, [&](int64_t& t) { ar.value(nullptr, t); });
        } else {  // 2: a hostile and a friendly clock
            ar.value("checkedAt", n.checkedAt);
            ar.value("hostileLeft", n.hostileLeft);
            ar.value("friendlyLeft", n.friendlyLeft);
            ar.value("held", n.held);
            ar.value("quietUntil", n.quietUntil);
            ar.value("restUntil", n.restUntil);
            ar.value("waiting", n.waiting);
        }
        if (ar.sectionVersion() >= 3) {  // 3: how long a fight that is no raid has gone on
            ar.value("fightFrom", n.fightFrom);
            ar.value("fightAt", n.fightAt);
        }
        if (ar.sectionVersion() >= 4) {  // 4: quest offers have a clock of their own
            ar.value("offerLeft", n.offerLeft);
        }
        ar.list("fired", n.fired, [&](IncidentFired& f) {
            ar.text("incident", f.incident);
            ar.value("at", f.at);
        });
        ar.value("incidents", n.incidents);
        ar.value("wealth", n.wealth);
        ar.value("points", n.points);
    });
    ar.section("disasters", 2, [&] {
        d.hasDisasters = true;
        DisasterState& s = d.disasters;
        ar.value("rngState", s.rngState);
        ar.value("rngIncrement", s.rngIncrement);
        ar.value("started", s.started);
        ar.list("active", s.active, [&](DisasterCondition& c) {
            uint8_t kind = static_cast<uint8_t>(c.kind);
            ar.value("kind", kind);
            ar.require(kind < kDisasterKindCount, "the save file has a disaster that does not exist");
            c.kind = static_cast<DisasterKind>(kind);
            ar.value("startedAt", c.startedAt);
            ar.value("endsAt", c.endsAt);
            ar.value("level", c.level);
            ar.value("female", c.female);
            ar.value("centreX", c.centre.x);
            ar.value("centreY", c.centre.y);
            ar.value("centreLevel", c.centre.level);
            int radius = static_cast<int>(c.radius);  // metres, whole
            ar.value("radius", radius);
            c.radius = static_cast<float>(radius);
            ar.value("nextStrike", c.nextStrike);
        });
        if (ar.sectionVersion() >= 2) {  // blight that spreads
            ar.list("blighted", s.blighted, [&](BlightedPlant& b) {
                ar.value("x", b.cell.x);
                ar.value("y", b.cell.y);
                ar.value("dies", b.dies);
            });
        }
    });
    ar.section("nature", 1, [&] {
        d.hasNature = true;
        NatureState& n = d.nature;
        ar.value("rngState", n.rngState);
        ar.value("rngIncrement", n.rngIncrement);
        ar.list("conditions", n.conditions, [&](NatureCondition& c) {
            ar.text("incident", c.incident);
            ar.value("startsAt", c.startsAt);
            ar.value("endsAt", c.endsAt);
        });
    });
    ar.section("fire", 1, [&] {
        ar.value("started", d.fire.started);
        ar.value("burntUp", d.fire.burntUp);
        ar.value("pawnsBurnt", d.fire.pawnsBurnt);
        ar.value("autoHome", d.fire.autoHome);
        ar.value("homeStarted", d.fire.homeStarted);
        ar.list("fires", d.fire.fires, [&](FireRecord& r) {
            ar.value("cell", r.cell);
            ar.value("size", r.fire.size);
            ar.value("age", r.fire.age);
            ar.value("plantDamage", r.fire.plantDamage);
            ar.require(r.fire.size > 0.0f && r.fire.size < 100.0f, "the save file has an impossible fire");
        });
        ar.list("burnt", d.fire.burnt, [&](BurntRecord& r) {
            ar.value("cell", r.cell);
            ar.value("at", r.at);
        });
        ar.list("home", d.fire.home, [&](int& cell) { ar.value("cell", cell); });
        saveParts(ar, "burning", e, &SaveEntity::burning, [&](Burning& b) { ar.value("until", b.until); });
    });
    ar.section("gas", 1, [&] {
        ar.value("releases", d.gas.releases);
        ar.list("cells", d.gas.cells, [&](GasRecord& r) {
            ar.value("cell", r.cell);
            ar.value("smoke", r.gas.smoke);
            ar.value("tox", r.gas.tox);
        });
    });
    ar.section("pools", 1, [&] {  // swimming pools and swimmers (docs/design/pools.md)
        saveParts(ar, "dug", e, &SaveEntity::poolPart, [&](PoolPart& p) {
            bool known = !std::isnan(p.ground);  // not yet, dug since the last step
            float ground = known ? p.ground : 0.0f;
            ar.value("known", known);
            ar.value("ground", ground);
            ar.value("byHand", p.byHand);
            ar.value("flip", p.flip);
            ar.value("emptying", p.emptying);
            p.ground = known ? ground : std::nanf("");
        });
        saveParts(ar, "swimmers", e, &SaveEntity::swim, [&](Swim& s) {
            ar.value("phase", s.phase);
            ar.value("stroke", s.stroke);
            ar.require(s.phase <= SwimPhase::GetOut && static_cast<int>(s.stroke) < kSwimStrokes, "the save file has a bad swimmer");
            ar.value("toX", s.toX);
            ar.value("toY", s.toY);
            ar.value("homeX", s.homeX);
            ar.value("homeY", s.homeY);
            ar.require(std::isfinite(s.toX) && std::isfinite(s.toY) && std::isfinite(s.homeX) && std::isfinite(s.homeY), "the save file has a bad swimmer");
            ar.value("until", s.until);
            ar.value("swum", s.swum);
            ar.value("move", s.move);
            ar.value("edgeX", s.edgeX);
            ar.value("edgeY", s.edgeY);
            ar.value("outX", s.outX);
            ar.value("outY", s.outY);
            ar.value("began", s.began);
            ar.value("pace", s.pace);
            ar.require(static_cast<int>(s.move) < kSwimStrokes && std::isfinite(s.edgeX) && std::isfinite(s.edgeY) && std::isfinite(s.pace),
                       "the save file has a bad swimmer");
        });
        saveParts(ar, "fresh", e, &SaveEntity::swimFresh, [&](SwimFresh& s) { ar.value("until", s.until); });
    });
    ar.section("oil", 1, [&] {
        d.oilSaved = true;
        ar.list("patches", d.oil.patches, [&](TarPatch& p) {
            ar.value("x", p.x);
            ar.value("y", p.y);
            ar.value("radius", p.radius);
            ar.value("seed", p.seed);
        });
        ar.list("leaks", d.oil.leaks, [&](OilLeak& l) {
            saveCell(ar, l.cell);
            ar.value("outlet", l.outlet);
            ar.list("from", l.from, [&](CellPos& c) { saveCell(ar, c); });
            ar.value("seconds", l.seconds);
            ar.value("burning", l.burning);
            ar.value("gas", l.gas);
            ar.value("left", l.left);
            ar.value("fluid", l.fluid);
            ar.require(static_cast<int>(l.fluid) < kFluidCount && !l.from.empty(), "the save file has a bad broken pipe");
        });
        ar.list("blasts", d.oil.blasts, [&](OilBlast& b) {
            ar.value("x", b.x);
            ar.value("y", b.y);
            ar.value("z", b.z);
            ar.value("level", b.level);
            ar.value("radius", b.radius);
            ar.value("damage", b.damage);
            ar.value("breaks", b.breaks);
            ar.value("steps", b.steps);
            ar.require(std::isfinite(b.x) && std::isfinite(b.y) && std::isfinite(b.z) && b.radius > 0.0f && b.radius < 100.0f,
                       "the save file has a bad blast");
        });
        saveParts(ar, "parts", e, &SaveEntity::oilPart, [&](OilPart& p) {
            ar.value("held", p.held);
            ar.value("plastic", p.plastic);
            ar.value("open", p.open);
            ar.value("valve", p.valve);
            ar.value("autoShut", p.autoShut);
            ar.value("tripped", p.tripped);
            ar.require(std::isfinite(p.held) && p.held >= 0.0 && std::isfinite(p.plastic) && p.plastic >= 0.0, "the save file has a bad oil machine");
        });
    });
    ar.section("waters", 2, [&] {
        const auto goods = [&](const char* name, std::vector<std::pair<std::string, int>>& list) {
            ar.list(name, list, [&](std::pair<std::string, int>& g) {
                ar.text("item", g.first);
                ar.value("count", g.second);
                ar.require(g.second > 0, "the save file has a bad pile of goods");
            });
        };
        ar.list("bodies", d.fishing.bodies, [&](FishBodySaved& b) {
            ar.group("anchor", [&] { saveCell(ar, b.anchor); });
            ar.value("kind", b.kind);
            ar.require(static_cast<int>(b.kind) <= static_cast<int>(WaterKind::Sea), "the save file has a bad water");
            ar.list("stock", b.stock, [&](std::pair<std::string, double>& s) {
                ar.text("fish", s.first);
                ar.value("count", s.second);
                ar.require(std::isfinite(s.second) && s.second >= 0.0, "the save file has a bad fish stock");
            });
            if (ar.sectionVersion() >= 2) {
                ar.value("meanDepth", b.meanDepth);
                ar.value("maxDepth", b.maxDepth);
                ar.require(std::isfinite(b.meanDepth) && std::isfinite(b.maxDepth), "the save file has a bad water");
            }
        });
        ar.list("labels", d.fishing.labels, [&](int& n) { ar.value(nullptr, n); });
        ar.list("grounds", d.fishing.zones, [&](FishingZone& z) {
            ar.value("id", z.id);
            ar.group("rect", [&] { saveRect(ar, z.rect); });
            ar.value("on", z.on);
            ar.value("keep", z.keep);
        });
        ar.list("lines", d.fishing.lines, [&](PlayerLine& l) {
            ar.value("pawn", l.pawn);
            ar.value("x", l.x);
            ar.value("y", l.y);
            ar.value("castAt", l.castAt);
            ar.value("biteAt", l.biteAt);
            ar.value("biteEnds", l.biteEnds);
        });
        ar.value("nextGround", d.fishing.nextZone);
        ar.value("draws", d.fishing.draws);
        ar.value("badAt", d.fishing.badAt);
        ar.value("rareAt", d.fishing.rareAt);
        ar.value("landed", d.fishing.landed);
        ar.list("boats", d.boats, [&](BoatSaved& b) {
            ar.value("craft", b.craft);
            goods("hold", b.hold);
            goods("wanted", b.wanted);
            BoatState& s = b.state;
            ar.value("work", s.work);
            ar.value("unloading", s.unloading);
            ar.value("task", s.task);
            ar.require(static_cast<int>(s.task) <= static_cast<int>(BoatTask::ComeIn), "the save file has a bad boat");
            ar.value("homeX", s.homeX);
            ar.value("homeY", s.homeY);
            ar.value("homeYaw", s.homeYaw);
            ar.value("goalX", s.goalX);
            ar.value("goalY", s.goalY);
            ar.list("route", s.route, [&](CellPos& c) { saveCell(ar, c); });
            ar.value("next", s.next);
            ar.value("due", s.due);
            ar.value("still", s.still);
            ar.value("backing", s.backing);
            ar.value("tries", s.tries);
            ar.value("since", s.since);
            ar.require(std::isfinite(s.goalX) && std::isfinite(s.goalY) && std::isfinite(s.homeX) && std::isfinite(s.homeY) && std::isfinite(s.due),
                       "the save file has a bad boat");
        });
        saveParts(ar, "traps", e, &SaveEntity::trapCatch, [&](SaveTrapCatch& t) {
            goods("fish", t.fish);
            ar.value("due", t.due);
        });
    });
    ar.section("flood", 1, [&] {
        ar.value("lostM3", d.flood.lostM3);
        ar.value("floatsLost", d.flood.floatsLost);
        ar.value("nextSource", d.flood.nextSource);
        ar.list("chunks", d.flood.chunks, [&](FloodChunkRecord& r) {
            ar.value("key", r.key);
            ar.value("awake", r.awake);
            ar.value("quiet", r.quiet);
        });
        ar.list("cells", d.flood.cells, [&](FloodRecord& r) {
            saveCell(ar, r.cell);
            ar.value("depth", r.depth);
            ar.value("east", r.flux[0]);
            ar.value("west", r.flux[1]);
            ar.value("north", r.flux[2]);
            ar.value("south", r.flux[3]);
        });
        ar.list("woken", d.flood.woken, [&](CellPos& c) { saveCell(ar, c); });
        ar.list("sources", d.flood.sources, [&](FloodSource& r) {
            ar.value("id", r.id);
            saveCell(ar, r.cell);
            ar.value("litresPerStep", r.litresPerStep);
            ar.value("steps", r.steps);
        });
    });
    ar.section("resonance", 2, [&] {
        saveParts(ar, "attunement", e, &SaveEntity::attunement, [&](SaveAttunement& a) { saveAttunementPart(ar, a); });
        saveParts(ar, "casting", e, &SaveEntity::casting, [&](SaveCasting& c) { saveCastingPart(ar, c); });
        saveParts(ar, "stunned", e, &SaveEntity::stunned, [&](Stunned& s) { ar.value("stepsLeft", s.stepsLeft); });
        saveParts(ar, "effects", e, &SaveEntity::resonanceFx, [&](ResonanceEffects& fx) { saveResonanceFxPart(ar, fx); });
    });
    ar.section("patch", 1, [&] {
        saveParts(ar, "patching", e, &SaveEntity::patching, [&](Patching& p) {
            ar.value("zone", p.zone);
            ar.value("stepsLeft", p.stepsLeft);
            ar.value("player", p.player);
            ar.require(p.zone >= 0 && p.zone < 64 && p.stepsLeft >= 0 && p.stepsLeft < 100000, "the save file has an impossible patch");
        });
    });
    ar.section("prisoners", 5, [&] {
        saveParts(ar, "prisoner", e, &SaveEntity::prisoner, [&](Prisoner& p) {
            ar.value("mode", p.mode);
            ar.value("resistance", p.resistance);
            ar.value("capturedAt", p.capturedAt);
            ar.value("nextChat", p.nextChat);
            if (ar.sectionVersion() >= 2) {  // executions
                ar.value("guiltyUntil", p.guiltyUntil);
            }
            if (ar.sectionVersion() >= 4) {  // slaves
                ar.value("will", p.will);
            }
            ar.require(static_cast<int>(p.mode) <= static_cast<int>(PrisonerMode::ReduceWill), "the save file has a bad prisoner mode");
        });
        if (ar.sectionVersion() >= 4) {
            saveParts(ar, "slave", e, &SaveEntity::slave, [&](Slave& s) {
                ar.value("suppression", s.suppression);
                ar.value("enslavedAt", s.enslavedAt);
                ar.value("nextSuppress", s.nextSuppress);
                ar.value("homeFaction", s.homeFaction);
                if (ar.sectionVersion() >= 5) {  // overseeing
                    ar.text("lastAct", s.lastAct);
                    ar.value("cowerUntil", s.cowerUntil);
                }
                ar.require(s.suppression >= 0.0f && s.suppression <= 1.0f, "the save file has a bad slave suppression");
            });
        }
        saveParts(ar, "prisonBed", e, &SaveEntity::prisonBed, [&](PrisonBed& b) { ar.value("marked", b.marked); });
        if (ar.sectionVersion() >= 3) {  // arrests
            saveParts(ar, "arrest", e, &SaveEntity::arrest, [&](ArrestOrder& a) { ar.value("by", a.by); });
        }
    });
    ar.section("levels", 2, [&] {
        ar.list("upperFloors", d.upperFloors, [&](CellPos& c) {
            saveCell(ar, c);
            ar.require(c.level >= 1, "the save file has an upper floor on the ground");
        });
        if (ar.sectionVersion() >= 2) {  // floor looks and deferred plans (docs/design/structure-support.md)
            ar.list("floorStyles", d.floorStyles, [&](SaveData::SavedFloorStyle& f) {
                saveCell(ar, f.cell);
                ar.text("def", f.def);
            });
            ar.list("deferredPlans", d.deferredPlans, [&](SaveData::SavedDeferredPlan& p) {
                ar.text("def", p.def);
                ar.text("stuff", p.stuff);
                saveCell(ar, p.cell);
                ar.value("rot", p.rot);
            });
        }
    });
    ar.section("fuel", 1, [&] {
        saveParts(ar, "fuel", e, &SaveEntity::fuel, [&](Fuel& f) { saveFuelPart(ar, f); });
    });
    ar.section("areas", 2, [&] {
        ar.value("nextId", d.areas.nextId);
        ar.list("areas", d.areas.areas, [&](Area& a) {
            ar.value("id", a.id);
            ar.text("name", a.name);
            ar.list("cells", a.cells, [&](CellPos& c) { saveCell(ar, c); });
        });
        ar.list("assigned", d.areas.assigned, [&](std::pair<Entity, AreaId>& p) {
            ar.value("pawn", p.first);
            ar.value("area", p.second);
        });
        if (ar.sectionVersion() >= 2) {  // older saves have no work square: the whole map
            ar.value("workHalf", d.areas.workHalf);
            ar.require(d.areas.workHalf >= 0 && d.areas.workHalf <= 100000, "the save file has a bad work square");
        }
    });
    ar.section("departments", 1, [&] { saveDepartmentsSection(ar, d); });
    ar.section("deep", 2, [&] {
        ar.list("defs", d.deep.defs, [&](std::string& s) { ar.text(nullptr, s); });
        ar.list("cells", d.deep.cells, [&](uint32_t& v) { ar.value(nullptr, v); });
        ar.list("defIndex", d.deep.defIndex, [&](uint32_t& v) { ar.value(nullptr, v); });
        ar.list("units", d.deep.units, [&](uint32_t& v) { ar.value(nullptr, v); });
        ar.require(d.deep.cells.size() == d.deep.defIndex.size() && d.deep.cells.size() == d.deep.units.size(),
                   "the save file's deep resource lists don't match");
        ar.list("workAt", d.deep.workAt, [&](CellPos& c) { saveCell(ar, c); });
        ar.list("work", d.deep.work, [&](double& v) { ar.value(nullptr, v); });
        ar.require(d.deep.workAt.size() == d.deep.work.size(), "the save file's machine work lists don't match");
        if (ar.sectionVersion() >= 2) {
            ar.list("tune", d.deep.tune, [&](std::string& s) { ar.text(nullptr, s); });
            ar.require(d.deep.tune.size() == d.deep.work.size(), "the save file's scanner tuning list doesn't match");
        }
        ar.value("rngState", d.deep.rngState);
        ar.value("rngIncrement", d.deep.rngIncrement);
        ar.value("found", d.deep.found);
        ar.value("portions", d.deep.portions);
    });
    ar.section("roofs", 4, [&] {
        ar.value("collapses", d.roofs.collapses);
        ar.list("thin", d.roofs.thin, [&](CellPos& c) { saveCell(ar, c); });
        ar.list("fallenThick", d.roofs.fallenThick, [&](int& cell) { ar.value("cell", cell); });
        ar.list("pending", d.roofs.pending, [&](CellPos& c) { saveCell(ar, c); });
        if (ar.sectionVersion() >= 2) {  // the roof areas (sneed 2026-12-06)
            ar.list("marks", d.roofMarks, [&](std::pair<uint64_t, RoofMark>& m) {
                ar.value("key", m.first);
                uint8_t mark = static_cast<uint8_t>(m.second);
                ar.value("mark", mark);
                ar.require(mark >= 1 && mark <= 2, "the save file has a bad roof area mark");
                m.second = static_cast<RoofMark>(mark);
            });
        }
        if (ar.sectionVersion() >= 3) {  // pitched roofs (docs/design/pitched-roofs.md)
            ar.list("pitched", d.pitchedRoofs, [&](PitchedRoofSaved& r) {
                ar.value("id", r.id);
                ar.group("rect", [&] { saveRect(ar, r.rect); });
                ar.text("want", r.want);
                ar.text("def", r.def);
                ar.text("stuff", r.stuff);
                ar.value("rot", r.rot);
                ar.value("repair", r.repair);
            });
        }
        if (ar.sectionVersion() >= 4) {  // glass house roof shapes (docs/design/glass-houses.md)
            ar.list("glassStyles", d.glassStyles, [&](std::pair<int, uint8_t>& g) {
                ar.value("cell", g.first);
                ar.value("style", g.second);
                ar.require(g.second <= 2, "the save file has a bad glass roof shape");
            });
        }
    });
    ar.section("crafting", 1, [&] {
        ar.value("rngState", d.craftingState.rngState);
        ar.value("rngIncrement", d.craftingState.rngIncrement);
        saveParts(ar, "storeIn", e, &SaveEntity::storeIn, [&](StoreIn& s) { ar.value("zone", s.zone); });
    });
    ar.section("repair", 1, [&] {
        saveParts(ar, "repair", e, &SaveEntity::repair, [&](SaveRepair& r) {
            ar.value("marked", r.marked);
            ar.text("order", r.order);
            ar.list("parts", r.parts, [&](std::string& name) { ar.text(nullptr, name); });
        });
    });
    ar.section("mentalBreaks", 1, [&] {
        saveParts(ar, "mentalBreaker", e, &SaveEntity::mentalBreaker, [&](MentalBreaker& b) { saveMentalBreakerPart(ar, b); });
    });
    ar.section("trade", 2, [&] {
        saveTrade(ar, d.trade);
        saveParts(ar, "visitor", e, &SaveEntity::visitor, [&](Visitor& v) {
            ar.value("visit", v.visit);
            ar.value("role", v.role);
            ar.require(static_cast<int>(v.role) <= static_cast<int>(VisitorRole::Arena), "the save file has a bad visitor role");
        });
    });
    if (Ar::kReading || !d.towns.empty()) {
        ar.section("towns", 1, [&] { ar.text("brain", d.towns); });
    }
    ar.section("quests", 7, [&] { saveQuests(ar, d.quests); });
    ar.section("inspirations", 1, [&] {
        saveParts(ar, "inspired", e, &SaveEntity::inspired, [&](Inspired& i) {
            ar.text("def", i.def);
            ar.value("startedAt", i.startedAt);
            ar.value("endsAt", i.endsAt);
        });
    });
    ar.section("world", 5, [&] {
        ar.value("enabled", d.world.enabled);
        ar.value("seed", d.world.seed);
        ar.value("width", d.world.width);
        ar.value("height", d.world.height);
        ar.value("startTile", d.world.startTile);
        ar.value("hash", d.worldHash);
        if (ar.sectionVersion() >= 2) {  // W5: another map's sim
            ar.value("visit", d.world.visit);
        }
        if (ar.sectionVersion() >= 3) {  // the planet generator
            ar.value("generator", d.world.generator);
        } else {
            d.world.generator = World::kNoiseGenerator;
        }
        if (ar.sectionVersion() >= 4) {  // one connected world
            ar.value("joined", d.world.joined);
        }
        if (ar.sectionVersion() >= 5) {
            ar.value("freshPrint", d.freshPrint);
            ar.list("chases", d.chases, [&](JoinedChase& c) {
                ar.value("tile", c.tile);
                ar.value("pawn", c.pawn);
                ar.value("from", c.from);
                ar.value("until", c.until);
                ar.value("back", c.back);
            });
        }
    });
    ar.section("caravans", 1, [&] { saveCaravans(ar, d); });
    ar.section("pods", 1, [&] { savePods(ar, d); });
    ar.section("expectations", 1, [&] {
        ar.value("wealth", d.moodWealth);
        ar.value("at", d.moodWealthAt);
    });
    ar.section("travel", 1, [&] { saveTravel(ar, d.travel); });
    ar.section("maps", 2, [&] {
        ar.list("maps", d.maps, [&](SaveOtherMap& m) {
            ar.value("tile", m.tile);
            ar.value("madeAt", m.madeAt);
            ar.list("save", m.save, [&](uint8_t& b) { ar.value(nullptr, b); });
        });
        if (ar.sectionVersion() >= 2) {  // joined tiles nobody is near (docs/design/joined-world.md)
            ar.list("asleep", d.asleep, [&](SleepingMap& m) {
                ar.value("tile", m.tile);
                ar.value("madeAt", m.madeAt);
                ar.value("seconds", m.seconds);
                ar.value("hash", m.hash);
                ar.list("save", m.save, [&](uint8_t& b) { ar.value(nullptr, b); });
            });
        }
        saveParts(ar, "away", e, &SaveEntity::away, [&](AwayPawn& a) {
            ar.value("tile", a.tile);
            ar.value("there", a.there);
            ar.group("social", [&] { saveSocialPart(ar, a.social, false); });  // maps 1: no lovin pause (it starts again at 0)
        });
    });
    ar.section("attendants", 1, [&] {  // the concubine role (docs/design/concubines.md)
        saveParts(ar, "role", e, &SaveEntity::concubineRole, [&](ConcubineRole& r) { ar.value("since", r.since); });
        saveParts(ar, "answer", e, &SaveEntity::roleAnswer, [&](RoleAnswer& r) { ar.value("nextOffer", r.nextOffer); });
        saveParts(ar, "attended", e, &SaveEntity::attended, [&](Attended& a) {
            ar.value("nextVisit", a.nextVisit);
            ar.value("until", a.until);
            ar.value("workSpeed", a.workSpeed);
            ar.value("nextMassage", a.nextMassage);
            ar.require(a.workSpeed >= 0.0f && a.workSpeed <= 100.0f, "the save file has an impossible work speed");
        });
    });
    ar.section("outings", 2, [&] {  // colonists walking out past the edge or home (docs/design/outland.md)
        saveParts(ar, "outings", e, &SaveEntity::outing, [&](Outing& o) {
            ar.value("leg", o.leg);
            ar.require(static_cast<int>(o.leg) <= static_cast<int>(OutingLeg::ToCell), "the save file has a bad outing");
            ar.value("tx", o.tx);
            ar.value("ty", o.ty);
            ar.group("edge", [&] { saveCell(ar, o.edge); });
            ar.group("cell", [&] { saveCell(ar, o.cell); });
            ar.value("walk", o.walk);
            ar.require(o.walk <= 2, "the save file has a bad outing walk");
            ar.value("repaths", o.repaths);
            ar.value("blocked", o.blocked);
            ar.value("byItself", o.byItself);
            ar.value("pathSlot", o.path.slot);
            ar.value("pathSerial", o.path.serial);
            if (ar.sectionVersion() >= 2) {
                ar.value("follow", o.follow);
                ar.value("turns", o.turns);
                ar.value("heading", o.heading);
                ar.value("hitM", o.hitM);
                ar.value("followed", o.followed);
                ar.require(o.follow >= -1 && o.follow <= 1 && o.turns < 3, "the save file has a bad outing");
            }
        });
    });
    ar.section("shuttleTrips", 2, [&] {  // trips by flying machine to other tiles (docs/design/outland.md step 3)
        ar.list("trips", d.shuttleTrips, [&](ShuttleTrip& t) {
            ar.value("stage", t.stage);
            ar.require(t.stage >= 0 && t.stage <= 3, "the save file has a bad trip");
            ar.value("fromMap", t.fromMap);
            ar.value("atMap", t.atMap);
            ar.value("to", t.to);
            ar.value("aircraft", t.aircraft);
            ar.text("def", t.def);
            ar.value("hp", t.hp);
            ar.list("pawns", t.pawns, [&](Entity& p) { ar.value(nullptr, p); });
            ar.value("wayX", t.wayX);
            ar.value("wayY", t.wayY);
            ar.value("padX", t.padX);
            ar.value("padY", t.padY);
            ar.value("progress", t.progress);
            ar.value("seconds", t.seconds);
            if (ar.sectionVersion() >= 2) {  // boats: what is in the hold and the tank
                ar.list("cargo", t.cargo, [&](ShuttleCargo& c) {
                    ar.text("item", c.item);
                    ar.value("count", c.count);
                });
                ar.value("fuel", t.fuel);
            }
        });
    });
    ar.section("comms", 2, [&] {  // the comms console's caravan requests (docs/design/comms-console.md); 2: the goodwill log
        ar.list("requests", d.trade.requests, [&](CaravanRequest& r) {
            ar.text("faction", r.faction);
            ar.text("traderKind", r.traderKind);
            ar.value("arriveAt", r.arriveAt);
        });
        ar.list("calls", d.trade.calls, [&](CommsCall& c) {
            ar.text("faction", c.faction);
            ar.value("at", c.at);
        });
        if (ar.sectionVersion() >= 2) {
            ar.list("goodwillLog", d.trade.goodwillLog, [&](GoodwillChange& g) {
                ar.text("faction", g.faction);
                ar.value("amount", g.amount);
                ar.text("reason", g.reason);
                ar.value("at", g.at);
            });
        }
    });
    ar.section("grudges", 2, [&] {  // people who strike back on this map (docs/design/factions.md)
        ar.list("grudges", d.trade.grudges, [&](Grudge& g) {
            ar.text("faction", g.faction);
            ar.value("strays", g.strays);
            ar.value("lastHit", g.lastHit);
            ar.value("until", g.until);
            ar.value("nextWave", g.nextWave);
            ar.value("waves", g.waves);
            if (ar.sectionVersion() >= 2) {
                ar.value("company", g.company);
            }
        });
    });
    ar.section("customs", 1, [&] {  // docs/design/customs.md
        ar.list("said", d.customs.said, [&](CustomRemark& r) {
            ar.text("faction", r.faction);
            ar.value("mind", r.mind);
            ar.value("at", r.at);
        });
        ar.list("dead", d.customs.dead, [&](CustomDead& c) {
            ar.value("body", c.body);
            ar.text("faction", c.faction);
            ar.text("name", c.name);
            ar.value("at", c.at);
        });
        ar.list("looked", d.customs.looked, [&](uint32_t& v) { ar.value(nullptr, v); });
        ar.value("day", d.customs.day);
    });
    ar.section("caller", 1, [&] {  // docs/design/party-line.md
        CallerState& c = d.caller;
        ar.list("marks", c.marks, [&](CallerMark& m) {
            ar.value("pawn", m.pawn);
            ar.value("lastCall", m.lastCall);
            ar.value("told", m.told);
            ar.require(m.told >= 0 && m.told < 1000, "the save file has a bad call");
        });
        ar.list("taken", c.taken, [&](CallerTaken& t) {
            ar.value("pawn", t.pawn);
            ar.value("goneAt", t.goneAt);
            ar.value("backAt", t.backAt);
        });
        ar.value("door", c.door);
        ar.value("doorTold", c.doorTold);
        ar.value("night", c.night);
        ar.value("calls", c.calls);
        ar.value("restDay", c.restDay);
        ar.require(std::isfinite(c.door) && c.door <= 1.0f && c.doorTold >= 0 && c.doorTold < 1000, "the save file has a bad door");
    });
    ar.section("arena", 1, [&] {  // the city's pit (docs/design/arena.md)
        ArenaState& a = d.arena;
        ar.value("visit", a.visit);
        ar.list("stable", a.stable, [&](ArenaFighter& f) {
            ar.value("pawn", f.pawn);
            ar.value("kind", f.kind);
            ar.value("won", f.won);
            ar.value("lost", f.lost);
        });
        ar.value("bout", a.bout);
        ar.value("red", a.red);
        ar.value("blue", a.blue);
        ar.value("phase", a.phase);
        ar.require(a.phase <= ArenaPhase::Result, "the save file has a bad arena phase");
        ar.value("phaseAt", a.phaseAt);
        ar.value("round", a.round);
        ar.value("points0", a.points[0]);
        ar.value("points1", a.points[1]);
        ar.value("winner", a.winner);
        ar.text("how", a.how);
        ar.list("lines", a.lines, [&](std::string& line) { ar.text(nullptr, line); });
    });
    ar.section("cityLife", 1, [&] {  // who works and lives in the city's rooms, and its garrison (docs/design/garrison.md)
        CityLifeState& c = d.cityLife;
        ar.value("visit", c.visit);
        ar.value("garrison", c.garrison);
        ar.list("people", c.people, [&](CityPerson& p) {
            ar.value("pawn", p.pawn);
            ar.value("work", p.work);
            ar.value("home", p.home);
            ar.value("nth", p.nth);
        });
        ar.list("guards", c.guards, [&](Entity& pawn) { ar.value(nullptr, pawn); });
        ar.list("up", c.up, [&](CityGuardUp& u) {
            ar.value("pawn", u.pawn);
            ar.value("until", u.until);
        });
        ar.value("alarmUntil", c.alarmUntil);
        ar.value("recruitAt", c.recruitAt);
        ar.value("leg", c.leg);
        ar.value("legAt", c.legAt);
        ar.value("area", c.area);
        ar.value("areaSince", c.areaSince);
        ar.value("finedAt", c.finedAt);
        ar.value("challenger", c.challenger);
        ar.value("stranger", c.stranger);
    });
    ar.section("cityDamage", 1, [&] {  // what is broken of the big city (docs/design/city-breaking.md)
        ar.list("marks", d.cityDamage, [&](district::BreakMark& m) {
            ar.value("what", m.what);
            ar.text("kind", m.kind);
            ar.value("x", m.x);
            ar.value("y", m.y);
            ar.value("z", m.z);
            ar.value("yaw", m.yaw);
            ar.value("taken", m.taken);
            ar.value("size", m.size);
            ar.value("day", m.day);
        });
    });
    ar.section("clock", 1, [&] {  // the step clock and the day length (docs/design/day-length.md)
        ar.value("steps", d.steps);
        ar.value("dayMinutes", d.dayMinutes);
        ar.value("calendarAcc", d.calendarAcc);
    });
    ar.section("landing", 3, [&] {  // the landing zone and shuttles (docs/design/landing.md)
        ar.value("nextId", d.landing.nextId);
        ar.list("zone", d.landing.zone, [&](int& cell) { ar.value(nullptr, cell); });
        ar.list("shuttles", d.landing.shuttles, [&](Shuttle& s) {
            ar.value("id", s.id);
            ar.value("building", s.building);
            ar.group("origin", [&] { saveCell(ar, s.origin); });
            ar.value("rot", s.rot);
            ar.value("phase", s.phase);
            ar.value("phaseStep", s.phaseStep);
            ar.value("visit", s.visit);
            ar.list("passengers", s.passengers, [&](ShuttlePassenger& p) {
                ar.text("kind", p.kind);
                ar.value("role", p.role);
            });
            if (ar.sectionVersion() >= 2) {  // other craft than the rules', raids, allies and quests
                ar.text("craft", s.craft);
                ar.text("faction", s.faction);
                ar.value("squad", s.squad);
                ar.value("quest", s.quest);
                ar.value("liftAt", s.liftAt);
            }
            if (ar.sectionVersion() >= 3) {  // the lander's guns
                saveShipGuns(ar, s.guns);
            }
        });
    });
    ar.section("airdrops", 1, [&] {  // craft over the map with paratroopers (docs/design/gliders.md)
        ar.value("nextId", d.airdrops.nextId);
        ar.list("runs", d.airdrops.runs, [&](AirdropRun& r) {
            ar.value("id", r.id);
            ar.text("craft", r.craft);
            ar.text("gear", r.gear);
            ar.text("faction", r.faction);
            ar.value("squad", r.squad);
            ar.value("startX", r.startX);
            ar.value("startY", r.startY);
            ar.value("dirX", r.dirX);
            ar.value("dirY", r.dirY);
            ar.value("z", r.z);
            ar.value("speed", r.speed);
            ar.value("zoneX", r.zoneX);
            ar.value("zoneY", r.zoneY);
            ar.value("startStep", r.startStep);
            ar.value("firstJump", r.firstJump);
            ar.value("gap", r.gap);
            ar.value("endStep", r.endStep);
            ar.value("jumped", r.jumped);
            ar.list("kinds", r.kinds, [&](std::string& kind) { ar.text(nullptr, kind); });
        });
    });
    ar.section("severed", 1, [&] {  // cut-off limbs and heads lying about (docs/design/body-health.md part F)
        ar.value("nextId", d.severed.nextId);
        ar.list("pieces", d.severed.pieces, [&](SeveredPiece& p) {
            ar.value("id", p.id);
            ar.value("from", p.from);
            ar.value("bit", p.bit);
            ar.value("x", p.x);
            ar.value("y", p.y);
            ar.value("level", p.level);
            ar.value("at", p.at);
            ar.require(p.bit != 0 && (p.bit & (p.bit - 1)) == 0 && (p.bit <= kSeveredHead || (p.bit & kSeveredWings) != 0), "the save file has an impossible severed piece");
        });
    });
    ar.section("godMode", 2, [&] {  // god mode for testing (docs/design/god-mode.md)
        ar.value("on", d.godMode.on);
        ar.text("researchCurrent", d.godMode.researchCurrent);
        ar.list("researchDone", d.godMode.researchDone, [&](std::string& name) { ar.text(nullptr, name); });
        std::vector<std::string> names;
        std::vector<double> points;
        for (const auto& [name, value] : d.godMode.researchProgress) {
            names.push_back(name);
            points.push_back(value);
        }
        ar.list("progressNames", names, [&](std::string& name) { ar.text(nullptr, name); });
        ar.list("progressPoints", points, [&](double& value) { ar.value(nullptr, value); });
        ar.require(names.size() == points.size(), "the save file's god mode research lists don't match");
        if (Ar::kReading) {
            d.godMode.researchProgress.clear();
            for (size_t i = 0; i < names.size(); ++i) {
                d.godMode.researchProgress[names[i]] = points[i];
            }
        }
        ar.list("gifts", d.godMode.gifts, [&](Entity& gift) { ar.value(nullptr, gift); });
        if (ar.sectionVersion() >= 2) {  // dev travel (docs/design/dev-travel.md)
            ar.value("safe", d.dev.safe);
            ar.value("peace", d.dev.peace);
            ar.value("homeX", d.dev.homeX);
            ar.value("homeY", d.dev.homeY);
            ar.list("devMaps", d.dev.maps, [&](DevMap& m) {
                ar.value("tile", m.tile);
                ar.value("leftAt", m.leftAt);
            });
        }
    });
    ar.section("devEvents", 1, [&] {  // what the developer menu made (docs/design/dev-events.md)
        const auto cells = [&](const char* name, std::vector<CellPos>& list) {
            ar.list(name, list, [&](CellPos& c) { saveCell(ar, c); });
        };
        const auto numbers = [&](const char* name, std::vector<uint32_t>& list) {
            ar.list(name, list, [&](uint32_t& n) { ar.value(nullptr, n); });
        };
        ar.value("next", d.devEvents.next);
        ar.list("records", d.devEvents.records, [&](DevEventRecord& r) {
            ar.value("id", r.id);
            ar.text("key", r.key);
            ar.text("label", r.label);
            ar.value("at", r.at);
            numbers("squads", r.squads);
            numbers("visits", r.visits);
            numbers("quests", r.quests);
            numbers("clusters", r.clusters);
            numbers("falls", r.falls);
            ar.list("disasters", r.disasters, [&](int& n) { ar.value(nullptr, n); });
            ar.list("weather", r.weather, [&](std::string& name) { ar.text(nullptr, name); });
            ar.list("mad", r.mad, [&](Entity& who) { ar.value(nullptr, who); });
            ar.list("ill", r.ill, [&](Entity& who) { ar.value(nullptr, who); });
            ar.text("disease", r.disease);
            cells("blighted", r.blighted);
            cells("plants", r.plants);
            ar.text("plant", r.plant);
        });
        ar.list("spawned", d.devSpawned, [&](std::pair<Entity, uint32_t>& s) {
            ar.value("thing", s.first);
            ar.value("event", s.second);
        });
    });
    ar.section("roads", 1, [&] {  // built roads and their damage (docs/design/roads.md)
        const auto point = [&](RoadVec& p) {
            ar.value("x", p.x);
            ar.value("y", p.y);
            ar.require(std::isfinite(p.x) && std::isfinite(p.y), "the save file has a bad road point");
        };
        ar.list("nodes", d.roads.nodes, point);
        ar.list("segments", d.roads.segments, [&](Roads::SavedSegment& g) {
            ar.text("kind", g.kind);
            ar.text("surface", g.surface);
            ar.text("pavement", g.pavement);
            ar.value("from", g.from);
            ar.value("to", g.to);
            ar.list("control", g.control, point);
            ar.list("crossings", g.crossings, [&](float& v) { ar.value(nullptr, v); });
            ar.value("autoRepair", g.autoRepair);
        });
        const auto cellByte = [&](std::pair<int, uint8_t>& c) {
            ar.value("cell", c.first);
            ar.value("v", c.second);
        };
        ar.list("wear", d.roads.wear, cellByte);
        ar.list("scorch", d.roads.scorch, cellByte);
        ar.list("broken", d.roads.broken, cellByte);
        ar.list("patched", d.roads.patched, [&](int& c) { ar.value(nullptr, c); });
        ar.list("craters", d.roads.craters, [&](RoadCrater& k) {
            ar.value("x", k.cell.x);
            ar.value("y", k.cell.y);
            ar.value("size", k.size);
            ar.value("seed", k.seed);
            ar.require(k.size == 1 || k.size == 3 || k.size == 5, "the save file has a bad road crater");
        });
    });
    // What flows now, so that a torn wire on a loaded game's first step is as live as it was (docs/design/power-wires.md).
    ar.section("powerWatts", 1, [&] {
        ar.list("watts", d.powerWatts, [&](std::pair<Entity, double>& w) {
            ar.value("thing", w.first);
            ar.value("watts", w.second);
        });
        ar.value("wiresLookAgain", d.wires.lookAgain);
    });
    ar.section("wires", 1, [&] {  // hanging power wires (docs/design/power-wires.md)
        ar.value("nextId", d.wires.nextId);
        const auto anchor = [&](WireAnchor& a) {
            saveCell(ar, a.cell);
            ar.value("high", a.high);
            ar.value("slot", a.slot);
        };
        ar.list("wires", d.wires.wires, [&](Wire& w) {
            ar.value("id", w.id);
            ar.group("a", [&] { anchor(w.a); });
            ar.group("b", [&] { anchor(w.b); });
            ar.value("state", w.state);
            ar.value("copper", w.copper);
            ar.value("hp", w.hp);
            ar.value("breakAt", w.breakAt);
            ar.value("remove", w.remove);
            ar.value("since", w.since);
            ar.require(w.state <= WireState::Broken && w.copper >= 0 && std::isfinite(w.hp) && w.breakAt >= 0.0f && w.breakAt <= 1.0f,
                       "the save file has a bad wire");
        });
        ar.list("shocked", d.wires.shocked, [&](Wires::Shocked& s) {
            ar.value("pawn", s.pawn);
            ar.value("until", s.until);
        });
        ar.list("sliding", d.wires.sliding, [&](std::pair<Entity, OffPole>& s) {
            ar.value("pawn", s.first);
            ar.value("lift", s.second.lift);
            ar.value("x", s.second.x);
            ar.value("y", s.second.y);
        });
    });
    ar.section("abilities", 2, [&] {  // mana (called psy in the file, as it was before 2026-12-26: old saves load), abilities, what minds hold and what flies (docs/design/abilities.md)
        const auto counts = [&](const char* name, std::map<std::string, int>& all) {
            std::vector<std::pair<std::string, int>> list(all.begin(), all.end());
            ar.list(name, list, [&](std::pair<std::string, int>& one) {
                ar.text("name", one.first);
                ar.value("value", one.second);
            });
            all = std::map<std::string, int>(list.begin(), list.end());
        };
        ar.value("freePsy", d.abilities.freeMana);
        ar.value("noWait", d.abilities.noWait);
        if (ar.sectionVersion() >= 2) {
            ar.value("foesCast", d.abilities.foesCast);
        }
        ar.list("states", d.abilities.states, [&](std::pair<Entity, AbilityState>& s) {
            ar.value("pawn", s.first);
            ar.value("psy", s.second.mana);
            counts("known", s.second.known);
            counts("cooldownFrom", s.second.cooldownFrom);
            counts("granted", s.second.granted);
            ar.require(std::isfinite(s.second.mana) && s.second.mana >= 0.0f, "the save file has a bad mana pool");
        });
        ar.list("grips", d.abilities.grips, [&](MindGrip& g) {
            ar.value("caster", g.caster);
            ar.value("what", g.what);
            ar.value("person", g.person);
            ar.text("ability", g.ability);
            ar.value("phase", g.phase);
            ar.value("step", g.step);
            ar.value("holdLeft", g.holdLeft);
            ar.value("holdMost", g.holdMost);
            ar.value("kg", g.kg);
            ar.value("x", g.x);
            ar.value("y", g.y);
            ar.value("z", g.z);
            ar.value("vx", g.vx);
            ar.value("vy", g.vy);
            ar.value("vz", g.vz);
            ar.value("wantX", g.wantX);
            ar.value("wantY", g.wantY);
            ar.value("wantZ", g.wantZ);
            ar.value("aimX", g.aimX);
            ar.value("aimY", g.aimY);
            ar.value("aimZ", g.aimZ);
            ar.value("open", g.open);
            ar.value("lock", g.lock);
            ar.value("health", g.health);
            ar.value("last", g.last);
            ar.value("drag", g.drag);
            ar.value("dragX", g.dragX);
            ar.value("dragY", g.dragY);
            ar.value("dragZ", g.dragZ);
            ar.value("placed", g.placed);
            ar.require(std::isfinite(g.dragX + g.dragY + g.dragZ), "the save file has a bad grip");
            ar.require(static_cast<int>(g.phase) <= static_cast<int>(GripPhase::Lower) && std::isfinite(g.x + g.y + g.z + g.vx + g.vy + g.vz + g.kg) &&
                           std::isfinite(g.wantX + g.wantY + g.wantZ + g.aimX + g.aimY + g.aimZ),
                       "the save file has a bad grip");
        });
        ar.list("flung", d.flung, [&](FlungBody& b) {
            ar.value("thing", b.thing);
            ar.value("x", b.x);
            ar.value("y", b.y);
            ar.value("z", b.z);
            ar.value("vx", b.vx);
            ar.value("vy", b.vy);
            ar.value("vz", b.vz);
            ar.value("qw", b.qw);
            ar.value("qx", b.qx);
            ar.value("qy", b.qy);
            ar.value("qz", b.qz);
            ar.value("wx", b.wx);
            ar.value("wy", b.wy);
            ar.value("wz", b.wz);
            ar.value("hx", b.hx);
            ar.value("hy", b.hy);
            ar.value("hz", b.hz);
            ar.value("kg", b.kg);
            ar.value("level", b.level);
            ar.value("stuff", b.stuff);
            ar.value("by", b.by);
            ar.value("last", b.last);
            ar.value("held", b.held);
            ar.value("steps", b.steps);
            ar.value("still", b.still);
            ar.value("bounces", b.bounces);
            ar.value("rotation", b.rotation);
            ar.require(std::isfinite(b.x + b.y + b.z + b.vx + b.vy + b.vz + b.wx + b.wy + b.wz + b.qw + b.qx + b.qy + b.qz) && b.kg > 0.0f && b.hx > 0.0f &&
                           b.hy > 0.0f && b.hz > 0.0f && static_cast<int>(b.stuff) <= static_cast<int>(FlungStuff::Soft) && b.level >= 0 && b.level < Map::kAllLevels,
                       "the save file has a bad flung thing");
        });
    });
    ar.section("frost", 1, [&] {  // what is in ice, and icy wind on its way (docs/design/abilities.md "Cone of cold")
        const auto place = [&](const char* x, const char* y, const char* z, cold::Vec& v) {
            ar.value(x, v.x);
            ar.value(y, v.y);
            ar.value(z, v.z);
            ar.require(std::isfinite(v.x + v.y + v.z), "the save file has a bad blast of cold");
        };
        ar.list("frozen", d.frost.frozen, [&](Frozen& f) {
            ar.value("thing", f.thing);
            ar.value("dose", f.dose);
            ar.value("stepsLeft", f.stepsLeft);
            ar.value("stepsMost", f.stepsMost);
            ar.value("wayX", f.wayX);
            ar.value("wayY", f.wayY);
            ar.value("wayZ", f.wayZ);
            ar.value("x", f.x);
            ar.value("y", f.y);
            ar.value("z", f.z);
            ar.value("health", f.health);
            ar.value("seed", f.seed);
            ar.value("pushed", f.pushed);
            ar.require(std::isfinite(f.dose + f.wayX + f.wayY + f.wayZ + f.x + f.y + f.z + f.health) && f.stepsLeft >= 0 && f.stepsMost >= 0, "the save file has something badly frozen");
        });
        ar.list("blasts", d.frost.blasts, [&](FrostSystem::SavedBlast& b) {
            ar.value("id", b.id);
            ar.value("caster", b.caster);
            ar.text("ability", b.ability);
            ar.value("level", b.level);
            ar.value("age", b.age);
            ar.value("flung", b.flung);
            ar.value("blowing", b.blowing);
            place("mouthX", "mouthY", "mouthZ", b.mouth);
            place("startX", "startY", "startZ", b.stream.start);
            place("goesX", "goesY", "goesZ", b.stream.way);
            ar.value("seed", b.stream.seed);
            ar.value("seconds", b.stream.age);
            ar.value("out", b.stream.out);
            ar.value("stopped", b.stream.stopped);
            ar.list("parcels", b.stream.parcels, [&](cold::Parcel& p) {
                place("x", "y", "z", p.at);
                place("vx", "vy", "vz", p.speed);
                ar.value("cold", p.cold);
                ar.value("gone", p.gone);
                ar.value("knocks", p.knocks);
                ar.value("last", p.last);
            });
            ar.require(b.level >= 0 && b.level < Map::kAllLevels && b.age >= 0 && b.stream.out >= 0 && std::isfinite(b.stream.age), "the save file has a bad blast of cold");
        });
        ar.value("nextBlast", d.frost.nextBlast);
    });
    ar.section("volcano", 1, [&] {  // how the volcano stands, cracks, bombs in the air and every metre of lava (docs/design/volcano.md)
        ar.value("mountain", d.volcanoHere);
        VolcanoState& v = d.volcano.state;
        ar.value("phase", v.phase);
        ar.value("left", v.left);
        ar.value("erupts", v.erupts);
        ar.value("power", v.power);
        ar.value("lava", v.lava);
        ar.value("bombs", v.bombs);
        ar.value("ash", v.ash);
        ar.value("smoke", v.smoke);
        ar.value("fire", v.fire);
        ar.value("seed", v.seed);
        ar.value("count", v.count);
        ar.require(static_cast<int>(v.phase) <= static_cast<int>(VolcanoPhase::Waning) && std::isfinite(v.power + v.lava + v.bombs + v.ash + v.smoke + v.fire),
                   "the save file has a bad volcano");
        ar.list("vents", d.volcano.vents, [&](LavaVent& c) {
            ar.value("id", c.id);
            ar.value("x", c.x);
            ar.value("y", c.y);
            ar.value("dirX", c.dirX);
            ar.value("dirY", c.dirY);
            ar.value("length", c.length);
            ar.value("rate", c.rate);
            ar.value("left", c.left);
            ar.value("age", c.age);
            ar.require(std::isfinite(c.x + c.y + c.dirX + c.dirY + c.length + c.rate) && c.length <= 1000.0f, "the save file has a bad crack in the ground");
        });
        ar.list("thrown", d.volcano.bombs, [&](LavaBomb& b) {
            ar.value("id", b.id);
            ar.value("x", b.x);
            ar.value("y", b.y);
            ar.value("z", b.z);
            ar.value("vx", b.vx);
            ar.value("vy", b.vy);
            ar.value("vz", b.vz);
            ar.value("size", b.size);
            ar.require(std::isfinite(b.x + b.y + b.z + b.vx + b.vy + b.vz + b.size), "the save file has a bad lava bomb");
        });
        ar.value("next", d.volcano.next);
        const auto field = [&](VolcanoSystem::SavedField& f) {
            ar.value("updates", f.updates);
            ar.value("gone", f.gone);
            ar.list("blocks", f.chunks, [&](VolcanoSystem::SavedChunk& c) {
                ar.value("key", c.key);
                ar.value("awake", c.awake);
                ar.value("still", c.still);
                ar.value("version", c.version);
            });
            ar.list("cells", f.cells, [&](VolcanoSystem::SavedCell& c) {
                ar.value("cell", c.cell);
                ar.value("melt", c.lava.melt);
                ar.value("heat", c.lava.heat);
                ar.value("crust", c.lava.crust);
                ar.value("rock", c.lava.rock);
                ar.value("laid", c.lava.laid);
                ar.value("vx", c.lava.vx);
                ar.value("vy", c.lava.vy);
                ar.value("over", c.lava.over);
                ar.require(std::isfinite(c.lava.melt + c.lava.heat + c.lava.crust + c.lava.rock + c.lava.laid + c.lava.vx + c.lava.vy) && c.lava.melt >= 0.0f,
                           "the save file has bad lava");
            });
        };
        field(d.volcano.lava);
        field(d.volcano.far);  // on the tile next door, where nobody has been
    });
    ar.section("cyclones", 1, [&] {  // twisters and cyclones on their way or over the map (docs/design/cyclone.md)
        ar.list("storms", d.cyclones.storms, [&](CycloneStorm& c) {
            ar.value("id", c.id);
            ar.value("kind", c.kind);
            ar.value("x", c.x);
            ar.value("y", c.y);
            ar.value("dirX", c.dirX);
            ar.value("dirY", c.dirY);
            ar.value("travel", c.travel);
            ar.value("core", c.core);
            ar.value("outer", c.outer);
            ar.value("peak", c.peak);
            ar.value("spin", c.spin);
            ar.value("strength", c.strength);
            ar.value("wait", c.wait);
            ar.value("age", c.age);
            ar.value("life", c.life);
            ar.value("fade", c.fade);
            ar.value("crosses", c.crosses);
            ar.value("weather", c.weather);
            ar.value("caster", c.caster);
            ar.value("seed", c.seed);
            ar.require(static_cast<int>(c.kind) <= static_cast<int>(CycloneKind::Cyclone) && c.core > 0.0f && c.outer > c.core &&
                           std::isfinite(c.x + c.y + c.dirX + c.dirY + c.travel + c.outer + c.peak + c.spin + c.strength),
                       "the save file has a bad storm");
        });
        ar.value("next", d.cyclones.next);
    });
    ar.section("timestop", 1, [&] {  // docs/design/abilities.md "Time stop"
        ar.value("held", d.held);
        ar.value("caster", d.timeStop.caster);
        ar.value("age", d.timeStop.age);
        ar.value("life", d.timeStop.life);
        ar.text("ability", d.timeStop.ability);
        ar.value("x", d.timeStop.x);
        ar.value("y", d.timeStop.y);
        ar.value("z", d.timeStop.z);
        ar.value("level", d.timeStop.level);
        ar.value("stopped", d.stopped);
        ar.value("freed", d.freed);
        ar.list("loosed", d.loosed, [&](Entity& thing) { ar.value(nullptr, thing); });
        ar.require(d.held >= 0 && d.timeStop.age >= 0 && d.timeStop.life >= 0 && std::isfinite(d.timeStop.x + d.timeStop.y + d.timeStop.z),
                   "the save file has a bad time stop");
    });
    ar.section("hitstop", 1, [&] {  // docs/design/hitstop.md
        ar.list("struck", d.struck, [&](Things::Struck& s) {
            ar.value("who", s.who);
            ar.value("left", s.left);
            ar.value("rest", s.rest);
            ar.require(s.left >= 0 && s.left <= 60 && s.rest >= 0 && s.rest <= 1000, "the save file has a bad hitstop");
        });
    });
    ar.section("singularities", 1, [&] {  // docs/design/abilities.md "Singularity"
        ar.list("wells", d.gravity.wells, [&](GravityWell& w) {
            ar.value("id", w.id);
            ar.value("caster", w.caster);
            ar.value("x", w.x);
            ar.value("y", w.y);
            ar.value("z", w.z);
            ar.value("floor", w.floor);
            ar.value("level", w.level);
            ar.value("reach", w.reach);
            ar.value("peak", w.peak);
            ar.value("core", w.core);
            ar.value("spin", w.spin);
            ar.value("age", w.age);
            ar.value("life", w.life);
            ar.value("seed", w.seed);
            ar.require(w.level >= 0 && w.level < Map::kAllLevels && w.age >= 0 && w.life > 0 && w.reach > 0.0f && w.reach < 100.0f && w.core > 0.0f &&
                           std::isfinite(w.x + w.y + w.z + w.floor + w.peak + w.spin),
                       "the save file has a bad singularity");
        });
        ar.value("next", d.gravity.next);
    });
    ar.section("portals", 1, [&] {  // docs/design/abilities.md "Dimensional door"
        ar.list("pairs", d.portals.pairs, [&](PortalPair& p) {
            ar.value("id", p.id);
            ar.value("caster", p.caster);
            for (PortalEnd& ball : p.end) {
                ar.value("x", ball.x);
                ar.value("y", ball.y);
                ar.value("z", ball.z);
                ar.value("level", ball.level);
                ar.require(ball.level >= 0 && ball.level < Map::kAllLevels && std::isfinite(ball.x + ball.y + ball.z), "the save file has a bad dimensional door");
            }
            ar.value("radius", p.radius);
            ar.value("age", p.age);
            ar.value("life", p.life);
            ar.list("within", p.within, [&](Entity& thing) { ar.value(nullptr, thing); });
            ar.require(p.age >= 0 && p.life > 0 && p.radius > 0.0f && p.radius < 20.0f, "the save file has a bad dimensional door");
        });
        ar.value("next", d.portals.next);
    });
    ar.section("martial", 2, [&] {  // docs/design/martial-arts.md, ability-tuning.md
        ar.list("focus", d.focus, [&](decltype(d.focus)::value_type& f) {
            ar.value("pawn", f.pawn);
            ar.value("focus", f.focus);
            ar.list("used", f.used, [&](std::pair<std::string, int>& u) {
                ar.text("ability", u.first);
                ar.value("times", u.second);
            });
            ar.require(std::isfinite(f.focus), "the save file has bad focus");
        });
        ar.list("moves", d.martial, [&](MartialMove& m) {
            ar.value("pawn", m.pawn);
            ar.text("ability", m.ability);
            ar.value("phase", m.phase);
            ar.value("step", m.step);
            ar.value("steps", m.steps);
            ar.value("dx", m.dx);
            ar.value("dy", m.dy);
            ar.value("left", m.left);
            ar.value("pace", m.pace);
            ar.value("angle", m.angle);
            ar.value("x", m.x);
            ar.value("y", m.y);
            ar.value("health", m.health);
            ar.value("stopped", m.stopped);
            ar.value("landed", m.landed);
            ar.value("at", m.at);
            ar.list("targets", m.targets, [&](Entity& aimed) { ar.value("thing", aimed); });
            ar.list("met", m.met, [&](Entity& hit) { ar.value("thing", hit); });
            if (ar.sectionVersion() >= 2) {  // flurry and guard (sneed 2026-12-31)
                ar.value("goes", m.goes);
                ar.value("kick", m.kick);
            }
            ar.require(m.phase <= MartialPhase::End && m.steps > 0 && m.step >= 0 && m.at >= 0 &&
                           std::isfinite(m.dx + m.dy + m.left + m.pace + m.angle + m.x + m.y + m.health + m.goes + m.kick),
                       "the save file has a bad martial art");
        });
        saveTuning(ar, d.abilityTuning);
        ar.value("spareFriends", d.spareFriends);
        ar.value("spareBuilt", d.spareBuilt);
        if (ar.sectionVersion() >= 2) {
            ar.value("allGuard", d.abilities.allGuard);  // every person who fights guards
        }
        d.martialSaved = true;
    });
    ar.section("surges", 1, [&] {  // shockwaves, blast waves, dragon's breath (docs/design/abilities.md)
        ar.list("surges", d.surge.surges, [&](SurgeSystem::Saved::One& one) {
            Surge& s = one.surge;
            const auto place = [&](const char* x, const char* y, const char* z, cold::Vec& v) {
                ar.value(x, v.x);
                ar.value(y, v.y);
                ar.value(z, v.z);
                ar.require(std::isfinite(v.x + v.y + v.z), "the save file has a bad surge");
            };
            ar.value("id", s.id);
            ar.value("caster", s.caster);
            ar.text("ability", s.ability);
            ar.value("level", s.level);
            ar.value("x", s.x);
            ar.value("y", s.y);
            ar.value("z", s.z);
            ar.value("dx", s.dx);
            ar.value("dy", s.dy);
            ar.value("dz", s.dz);
            ar.value("age", s.age);
            ar.value("blowing", s.blowing);
            ar.value("seed", s.seed);
            ar.value("flung", s.flung);
            ar.list("done", s.done, [&](Entity& hit) { ar.value("thing", hit); });
            ar.list("doses", s.doses, [&](Surge::Dose& o) {
                ar.value("thing", o.thing);
                ar.value("parcels", o.parcels);
                ar.value("due", o.due);
                ar.value("dealt", o.dealt);
                ar.value("wayX", o.wayX);
                ar.value("wayY", o.wayY);
                ar.value("thrown", o.thrown);
                ar.require(std::isfinite(o.parcels + o.due + o.dealt + o.wayX + o.wayY), "the save file has a bad surge");
            });
            place("startX", "startY", "startZ", one.stream.start);
            place("goesX", "goesY", "goesZ", one.stream.way);
            ar.value("streamSeed", one.stream.seed);
            ar.value("seconds", one.stream.age);
            ar.value("out", one.stream.out);
            ar.value("stopped", one.stream.stopped);
            ar.list("parcels", one.stream.parcels, [&](cold::Parcel& p) {
                place("x", "y", "z", p.at);
                place("vx", "vy", "vz", p.speed);
                ar.value("heat", p.cold);
                ar.value("gone", p.gone);
                ar.value("knocks", p.knocks);
                ar.value("last", p.last);
            });
            ar.require(s.level >= 0 && s.level < Map::kAllLevels && s.age >= 0 && one.stream.out >= 0 && std::isfinite(one.stream.age + s.x + s.y + s.z + s.dx + s.dy + s.dz),
                       "the save file has a bad surge");
        });
        ar.value("next", d.surge.next);
        ar.value("spareOwn", d.surge.spareOwn);
    });
    ar.section("roots", 1, [&] {  // who is bound (docs/design/abilities.md "Entangling roots")
        ar.list("rooted", d.roots.rooted, [&](Rooted& r) {
            ar.value("id", r.id);
            ar.value("thing", r.thing);
            ar.value("caster", r.caster);
            ar.text("ability", r.ability);
            ar.value("hold", r.hold);
            ar.value("holdMost", r.holdMost);
            ar.value("stepsLeft", r.stepsLeft);
            ar.value("age", r.age);
            ar.value("x", r.x);
            ar.value("y", r.y);
            ar.value("z", r.z);
            ar.value("level", r.level);
            ar.value("health", r.health);
            ar.value("wide", r.wide);
            ar.value("tall", r.tall);
            ar.value("seed", r.seed);
            ar.require(r.level >= 0 && r.level < Map::kAllLevels && r.stepsLeft > 0 && r.age >= 0 && r.wide > 0.0f && r.wide < 50.0f &&
                           std::isfinite(r.hold + r.holdMost + r.x + r.y + r.z + r.health + r.tall),
                       "the save file has bad roots");
        });
        ar.value("next", d.roots.next);
    });
    ar.section("frostnova", 1, [&] {  // docs/design/abilities.md "Frost nova"
        ar.list("rings", d.nova.rings, [&](NovaRing& r) {
            ar.value("id", r.id);
            ar.value("caster", r.caster);
            ar.text("ability", r.ability);
            ar.value("x", r.x);
            ar.value("y", r.y);
            ar.value("z", r.z);
            ar.value("radius", r.radius);
            ar.value("speed", r.speed);
            ar.value("level", r.level);
            ar.value("age", r.age);
            ar.value("seed", r.seed);
            ar.require(std::isfinite(r.x + r.y + r.z + r.radius + r.speed) && r.radius > 0.0f && r.radius < 60.0f && r.speed > 0.0f && r.level >= 0 && r.level < Map::kAllLevels && r.age >= 0,
                       "the save file has a bad frost nova");
            ar.list("cells", r.cells, [&](uint8_t& cell) { ar.value("in", cell); });
            ar.list("done", r.done, [&](Entity& had) { ar.value("thing", had); });
            const int wide = 2 * r.half() + 1;
            ar.require(r.cells.size() == static_cast<size_t>(wide * wide), "the save file has a bad frost nova");
        });
        ar.list("feet", d.nova.feet, [&](FrozenFeet& f) {
            ar.value("id", f.id);
            ar.value("thing", f.thing);
            ar.value("caster", f.caster);
            ar.text("ability", f.ability);
            ar.value("x", f.x);
            ar.value("y", f.y);
            ar.value("z", f.z);
            ar.value("level", f.level);
            ar.value("stepsLeft", f.stepsLeft);
            ar.value("stepsMost", f.stepsMost);
            ar.value("age", f.age);
            ar.value("health", f.health);
            ar.value("harm", f.harm);
            ar.value("melted", f.melted);
            ar.value("wayX", f.wayX);
            ar.value("wayY", f.wayY);
            ar.value("seed", f.seed);
            ar.require(f.level >= 0 && f.level < Map::kAllLevels && f.stepsLeft > 0 && f.stepsMost > 0 && f.age >= 0 &&
                           std::isfinite(f.x + f.y + f.z + f.health + f.harm + f.melted + f.wayX + f.wayY),
                       "the save file has somebody's feet badly frozen");
        });
        ar.value("next", d.nova.next);
    });
    ar.section("blizzards", 1, [&] {  // docs/design/abilities.md "Blizzard"
        ar.list("storms", d.blizzards.storms, [&](Blizzard& b) {
            ar.value("id", b.id);
            ar.value("caster", b.caster);
            ar.text("ability", b.ability);
            ar.value("x", b.x);
            ar.value("y", b.y);
            ar.value("z", b.z);
            ar.value("radius", b.radius);
            ar.value("high", b.high);
            ar.value("level", b.level);
            ar.value("age", b.age);
            ar.value("life", b.life);
            ar.value("thaw", b.thaw);
            ar.value("seed", b.seed);
            ar.require(std::isfinite(b.x + b.y + b.z + b.radius + b.high) && b.radius > 0.0f && b.radius < 60.0f && b.level >= 0 && b.level < Map::kAllLevels && b.age >= 0 && b.life > 0 &&
                           b.thaw > 0 && b.life < 1000000 && b.thaw < 1000000,
                       "the save file has a bad blizzard");
            ar.list("cells", b.cells, [&](uint8_t& cell) { ar.value("in", cell); });
            const int wide = 2 * b.half() + 1;
            ar.require(b.cells.size() == static_cast<size_t>(wide * wide), "the save file has a bad blizzard");
        });
        ar.list("chilled", d.blizzards.chilled, [&](Chilled& c) {
            ar.value("thing", c.thing);
            ar.value("slow", c.slow);
            ar.value("peak", c.peak);
            ar.require(c.slow >= 0.0f && c.slow < 1.0f && c.peak >= 0.0f && c.peak < 1.0f, "the save file has somebody badly chilled");
        });
        ar.value("next", d.blizzards.next);
    });
    ar.section("waves", 1, [&] {  // docs/design/abilities.md "Crushing wave"
        ar.list("waves", d.waves.waves, [&](Wave& w) {
            ar.value("id", w.id);
            ar.value("caster", w.caster);
            ar.text("ability", w.ability);
            ar.value("level", w.level);
            ar.value("x", w.x);
            ar.value("y", w.y);
            ar.value("dx", w.dx);
            ar.value("dy", w.dy);
            ar.value("age", w.age);
            ar.value("flung", w.flung);
            ar.list("struck", w.struck, [&](Wave::Struck& s) {
                ar.value("thing", s.thing);
                ar.value("next", s.next);
                ar.value("hurt", s.hurt);
            });
            ar.list("loads", w.loads, [&](Wave::Load& l) {
                ar.value("thing", l.thing);
                ar.value("peak", l.peak);
                ar.value("dealt", l.dealt);
            });
            ar.value("cornerX", w.water.x0);
            ar.value("cornerY", w.water.y0);
            const size_t cells = static_cast<size_t>(wave::kCells);
            const auto floats = [&](const char* name, std::vector<float>& all) {
                ar.list(name, all, [&](float& v) {
                    ar.value(nullptr, v);
                    ar.require(std::isfinite(v), "the save file has a bad wave");
                });
                ar.require(all.size() == cells, "the save file has a bad wave");
            };
            floats("depth", w.water.h);
            floats("flowX", w.water.mx);
            floats("flowY", w.water.my);
            floats("bed", w.water.bed);
            floats("foam", w.water.foam);
            ar.list("ground", w.water.ground, [&](uint8_t& v) { ar.value(nullptr, v); });
            ar.list("source", w.water.source, [&](uint8_t& v) { ar.value(nullptr, v); });
            ar.require(w.water.ground.size() == cells && w.water.source.size() == cells && w.age >= 0 && w.level >= 0 && w.level < Map::kAllLevels &&
                           std::isfinite(w.x + w.y + w.dx + w.dy + w.water.x0 + w.water.y0),
                       "the save file has a bad wave");
        });
        ar.list("soaked", d.waves.soaked, [&](WaveSystem::Soaked& s) {
            ar.value("level", s.level);
            ar.value("cell", s.cell);
            ar.value("until", s.until);
        });
        ar.list("drenched", d.waves.drenched, [&](WaveSystem::Drenched& s) {
            ar.value("thing", s.thing);
            ar.value("until", s.until);
        });
        ar.value("next", d.waves.next);
    });
    ar.section("meteors", 1, [&] {  // docs/design/abilities.md "Meteor"
        ar.list("falls", d.meteors.falls, [&](MeteorFall& m) {
            ar.value("id", m.id);
            ar.value("caster", m.caster);
            ar.value("x", m.x);
            ar.value("y", m.y);
            ar.value("z", m.z);
            ar.value("dirX", m.dirX);
            ar.value("dirY", m.dirY);
            ar.value("dirZ", m.dirZ);
            ar.value("speed", m.speed);
            ar.value("size", m.size);
            ar.value("whole", m.whole);
            ar.value("level", m.level);
            ar.value("fall", m.fall);
            ar.value("age", m.age);
            ar.value("struck", m.struck);
            ar.value("seed", m.seed);
            ar.list("chunks", m.chunks, [&](MeteorChunk& c) {
                ar.value("x", c.x);
                ar.value("y", c.y);
                ar.value("z", c.z);
                ar.value("vx", c.vx);
                ar.value("vy", c.vy);
                ar.value("vz", c.vz);
                ar.value("size", c.size);
                ar.value("level", c.level);
                ar.value("born", c.born);
                ar.value("land", c.land);
                ar.value("down", c.down);
                ar.require(c.level >= 0 && c.level < Map::kAllLevels && c.land >= c.born && std::isfinite(c.x + c.y + c.z + c.vx + c.vy + c.vz + c.size),
                           "the save file has a bad lump of a meteor");
            });
            ar.require(m.level >= 0 && m.level < Map::kAllLevels && m.age >= 0 && m.fall > 0 && m.speed > 1.0f && m.speed < 5000.0f && m.size > 0.0f && m.size < 20.0f &&
                           std::isfinite(m.x + m.y + m.z + m.dirX + m.dirY + m.dirZ + m.whole),
                       "the save file has a bad meteor");
        });
        ar.list("blows", d.meteors.blows, [&](MeteorSystem::Blow& b) {
            ar.value("radius", b.radius);
            ar.value("damage", b.damage);
            ar.text("type", b.type);
        });
        ar.value("next", d.meteors.next);
        ar.list("scars", d.meteors.scars, [&](MeteorScar& s) {
            ar.value("x", s.x);
            ar.value("y", s.y);
            ar.value("radius", s.radius);
            ar.value("dirX", s.dirX);
            ar.value("dirY", s.dirY);
            ar.value("seed", s.seed);
            ar.value("at", s.at);
            ar.require(s.radius > 0.1f && s.radius < 30.0f && std::isfinite(s.x + s.y + s.dirX + s.dirY), "the save file has a bad crater");
        });
    });
    ar.section("spells", 5, [&] {  // casts, fireballs in the air, hands kept free for them, people getting clear (docs/design/abilities.md)
        ar.list("casts", d.spells.casts, [&](SpellCast& c) {
            ar.value("caster", c.caster);
            ar.text("ability", c.ability);
            ar.value("phase", c.phase);
            ar.value("step", c.step);
            ar.value("since", c.since);
            ar.value("power", c.power);
            ar.value("go", c.go);
            ar.value("aimX", c.aimX);
            ar.value("aimY", c.aimY);
            ar.value("aimZ", c.aimZ);
            ar.value("open", c.open);
            ar.value("lock", c.lock);
            ar.value("level", c.level);
            ar.value("steady", c.steady);
            ar.value("heldX", c.heldX);
            ar.value("heldY", c.heldY);
            ar.value("health", c.health);
            if (ar.sectionVersion() >= 2) {
                ar.value("blast", c.blast);
            }
            if (ar.sectionVersion() >= 3) {
                ar.value("shot", c.shot);
                ar.list("marks", c.marks, [&](Entity& whom) { ar.value("whom", whom); });
            }
            ar.require(static_cast<int>(c.phase) <= static_cast<int>(SpellPhase::Throw) && c.power >= 0.0f && c.power <= 1.0f && c.level >= 0 && c.level < Map::kAllLevels &&
                           std::isfinite(c.aimX + c.aimY + c.aimZ + c.heldX + c.heldY + c.health),
                       "the save file has a bad spell");
        });
        ar.list("balls", d.spells.balls, [&](SpellBall& b) {
            ar.value("id", b.id);
            ar.value("caster", b.caster);
            ar.text("ability", b.ability);
            ar.value("power", b.power);
            ar.value("x", b.x);
            ar.value("y", b.y);
            ar.value("z", b.z);
            ar.value("vx", b.vx);
            ar.value("vy", b.vy);
            ar.value("vz", b.vz);
            ar.value("level", b.level);
            ar.value("age", b.age);
            if (ar.sectionVersion() >= 4) {
                ar.value("lock", b.lock);
            }
            if (ar.sectionVersion() >= 5) {
                ar.value("turn", b.turn);
                ar.value("turns", b.turns);
                ar.require(std::isfinite(b.turn) && b.turns >= 0 && b.turns < 100000, "the save file has a bad shadowbolt");
            }
            ar.require(b.power >= 0.0f && b.power <= 1.0f && b.level >= 0 && b.level < Map::kAllLevels && std::isfinite(b.x + b.y + b.z + b.vx + b.vy + b.vz),
                       "the save file has a bad fireball");
        });
        ar.value("nextBall", d.spells.nextBall);
        if (ar.sectionVersion() >= 3) {
            ar.list("zones", d.spells.zones, [&](DarkZone& zone) {  // starless maws
                ar.value("id", zone.id);
                ar.value("caster", zone.caster);
                ar.value("side", zone.side);
                ar.text("ability", zone.ability);
                ar.value("x", zone.x);
                ar.value("y", zone.y);
                ar.value("z", zone.z);
                ar.value("radius", zone.radius);
                ar.value("level", zone.level);
                ar.value("age", zone.age);
                ar.require(std::isfinite(zone.x + zone.y + zone.z + zone.radius) && zone.radius > 0.0f && zone.radius < 60.0f && zone.level >= 0 && zone.level < Map::kAllLevels && zone.age >= 0,
                           "the save file has a bad dark");
                ar.list("cells", zone.cells, [&](uint8_t& cell) { ar.value("in", cell); });
                const int wide = 2 * zone.half() + 1;
                ar.require(zone.cells.size() == static_cast<size_t>(wide * wide), "the save file has a bad dark");
            });
        }
        saveParts(ar, "hands", e, &SaveEntity::handsFree, [&](HandsFree& h) {
            ar.value("weapon", h.weapon);
            ar.value("putLeft", h.putLeft);
            ar.value("putFrom", h.putFrom);
            ar.value("keep", h.keep);
            ar.require(h.putLeft >= 0 && h.keep >= 0, "the save file has bad free hands");
        });
        saveParts(ar, "clear", e, &SaveEntity::gettingClear, [&](GettingClear& g) { ar.value("stepsLeft", g.stepsLeft); });
    });
    ar.section("burials", 1, [&] {  // graves, funerals, what to do with a body (docs/design/burials.md)
        const auto mourners = [&](std::vector<Mourner>& all) {
            ar.list("mourners", all, [&](Mourner& m) {
                ar.value("who", m.who);
                ar.value("tie", m.tie);
                ar.require(m.tie <= MournTie::Spouse, "the save file has a bad mourner");
            });
        };
        saveParts(ar, "graves", e, &SaveEntity::grave, [&](Grave& g) {
            ar.value("reservedFor", g.reservedFor);
            ar.value("closed", g.closed);
            ar.value("wantClose", g.wantClose);
            ar.value("wantOpen", g.wantOpen);
            ar.value("burning", g.burning);
            ar.value("work", g.work);
            ar.value("funeral", g.funeral);
            ar.value("outcome", g.outcome);
            ar.value("funeralAt", g.funeralAt);
            ar.require(g.funeral <= FuneralState::Missed && g.outcome <= FuneralOutcome::Heartwarming &&
                           std::isfinite(g.work) && g.work >= 0.0,
                       "the save file has a bad grave");
            ar.list("dead", g.dead, [&](BuriedPerson& who) {
                ar.text("name", who.name);
                ar.value("age", who.age);
                ar.value("own", who.own);
                ar.value("died", who.died);
                ar.value("buried", who.buried);
                ar.text("cause", who.cause);
                mourners(who.mourners);
                ar.list("missedBy", who.missedBy, [&](std::string& name) { ar.text(nullptr, name); });
            });
        });
        saveParts(ar, "marks", e, &SaveEntity::bodyMark, [&](BodyMark& m) {
            ar.value("order", m.order);
            ar.require(m.order <= BodyOrder::Leave, "the save file has a bad order for a body");
        });
        saveParts(ar, "deaths", e, &SaveEntity::deathRecord, [&](DeathRecord& record) {
            ar.value("at", record.at);
            mourners(record.mourners);
        });
    });
    ar.section("jumpPacks", 1, [&] {  // a worn or lying jump pack's fuel (docs/design/aircraft.md)
        saveParts(ar, "fuel", e, &SaveEntity::jumpPackFuel, [&](JumpPackFuel& f) {
            ar.value("fuel", f.fuel);
            ar.require(std::isfinite(f.fuel) && f.fuel >= 0.0f, "the save file has a bad jump pack");
        });
    });
    ar.section("facilities", 1, [&] {  // graves, pods, the machine workshop (docs/design/facilities.md)
        ar.value("mechOrder", d.mechOrder);
        ar.require(static_cast<int>(d.mechOrder) <= static_cast<int>(MechOrder::Recharge), "the save file has a bad machine order");
        saveParts(ar, "buildings", e, &SaveEntity::facility, [&](Facility& f) {
            ar.value("held", f.held);
            ar.value("wanted", f.wanted);
            ar.value("speaker", f.speaker);
            ar.value("since", f.since);
            ar.value("readyAt", f.readyAt);
            ar.value("progress", f.progress);
            ar.value("needed", f.needed);
            ar.require(std::isfinite(f.progress) && std::isfinite(f.needed) && f.progress >= 0.0 && f.needed >= 0.0,
                       "the save file has a bad building cycle");
            ar.value("unpowered", f.unpowered);
            ar.text("mode", f.mode);
            ar.value("autoUse", f.autoUse);
            ar.list("genes", f.genes, [&](std::string& gene) { ar.text(nullptr, gene); });
        });
        saveParts(ar, "inside", e, &SaveEntity::insideFacility, [&](InsideFacility& i) {
            ar.value("building", i.building);
            ar.group("cell", [&] { saveCell(ar, i.cell); });
        });
        saveParts(ar, "dead", e, &SaveEntity::lyingDead, [&](LyingDead& l) { ar.value("since", l.since); });
        saveParts(ar, "machines", e, &SaveEntity::colonyMech, [&](ColonyMech& m) {
            ar.value("energy", m.energy);
            ar.require(m.energy >= 0.0f && m.energy <= 1.0f, "the save file has a bad machine");
            ar.value("charging", m.charging);
            ar.value("dormant", m.dormant);
            ar.value("waste", m.waste);
        });
        saveParts(ar, "genes", e, &SaveEntity::extraGenes, [&](ExtraGenes& g) {
            ar.list("genes", g.genes, [&](std::string& gene) { ar.text(nullptr, gene); });
        });
    });
    ar.section("binders", 1, [&] {  // who commands the colony's machines (docs/design/binders.md)
        saveParts(ar, "links", e, &SaveEntity::binder, [&](Binder&) {});
        saveParts(ar, "minds", e, &SaveEntity::machineMind, [&](MachineMind& m) {
            ar.value("own", m.own);
            ar.require(m.own <= static_cast<uint8_t>(MechOrder::Recharge) + 1, "the save file has a bad machine order");
            ar.value("since", m.since);
            ar.value("lostAt", m.lostAt);
            ar.value("wasCharging", m.wasCharging);
            ar.value("hasPost", m.hasPost);
            ar.group("post", [&] { saveCell(ar, m.post); });
        });
    });
    ar.section("riding", 3, [&] {  // riders, their mounts and those on the way to one (docs/design/riding.md)
        ar.value("trips", d.riding.trips);
        ar.value("playersCraft", d.riding.playersCraft);
        saveParts(ar, "riders", e, &SaveEntity::rider, [&](Rider& r) {
            ar.value("mount", r.mount);
            ar.value("craft", r.craft);
            ar.value("seat", r.seat);
            ar.value("headX", r.headX);
            ar.value("headY", r.headY);
            ar.value("pace", r.pace);
            ar.value("lift", r.lift);
            ar.value("aim", r.aim);
            ar.value("wind", r.wind);
            ar.value("blown", r.blown);
            ar.value("trip", r.trip);
            ar.value("way", r.way);
            ar.value("idle", r.idle);
            ar.value("stuck", r.stuck);
            ar.value("backing", r.backing);
            ar.value("fx", r.fx);
            ar.value("fy", r.fy);
            ar.value("boost", r.boost);
            ar.value("inputAt", r.inputAt);
            if (ar.sectionVersion() >= 2) {
                ar.value("boarding", r.boarding);
                ar.value("boardSteps", r.boardSteps);
                ar.value("side", r.side);
                ar.value("fromX", r.fromX);
                ar.value("fromY", r.fromY);
                ar.require(std::isfinite(r.fromX) && std::isfinite(r.fromY) && r.boarding >= 0 && r.boarding <= r.boardSteps, "the save file has a bad rider");
            }
            if (ar.sectionVersion() >= 3) {
                ar.value("stay", r.stay);
                ar.value("held", r.held);
            }
            ar.require(std::isfinite(r.headX) && std::isfinite(r.headY) && std::isfinite(r.pace) && r.pace >= 0.0f && std::isfinite(r.lift) &&
                           std::isfinite(r.aim) && std::isfinite(r.wind) && std::isfinite(r.fx) && std::isfinite(r.fy),
                       "the save file has a bad rider");
        });
        saveParts(ar, "mounts", e, &SaveEntity::mount, [&](Mount& m) { ar.value("rider", m.rider); });
        saveParts(ar, "mountUps", e, &SaveEntity::mountUp, [&](MountUp& m) {
            ar.value("mount", m.mount);
            ar.value("craft", m.craft);
            ar.value("seat", m.seat);
            ar.value("trip", m.trip);
            ar.value("until", m.until);
        });
        if (ar.sectionVersion() >= 2) {
            saveParts(ar, "gettingOff", e, &SaveEntity::gotOff, [&](GotOff& g) {
                ar.value("mount", g.mount);
                ar.value("craft", g.craft);
                ar.value("seat", g.seat);
                ar.value("side", g.side);
                ar.value("left", g.left);
                ar.value("steps", g.steps);
            });
            saveParts(ar, "saddled", e, &SaveEntity::saddled, [&](Saddled&) {});
        }
        if (ar.sectionVersion() >= 3) {
            saveParts(ar, "ownRides", e, &SaveEntity::ownRide, [&](OwnRide& o) {
                ar.value("mount", o.mount);
                ar.value("craft", o.craft);
            });
        }
    });
    ar.section("mountCalls", 1, [&] {  // the player's own mounts, and mounts on their way to somebody (docs/design/mount-calls.md)
        MountCallState& m = d.mountCalls;
        ar.value("last", m.last);
        ar.value("nextId", m.nextId);
        ar.value("readyAt", m.readyAt);
        ar.text("lostName", m.lostName);
        ar.list("mounts", m.records, [&](CallRecord& r) {
            ar.value("id", r.id);
            ar.text("def", r.def);
            ar.text("name", r.name);
            ar.value("serial", r.serial);
            ar.value("look", r.look);
            ar.value("female", r.female);
            ar.value("bornAt", r.bornAt);
            ar.value("out", r.out);
            ar.value("lost", r.lost);
            ar.value("tile", r.tile);
            ar.value("hp", r.hp);
            ar.value("fuel", r.fuel);
            ar.value("readyAt", r.readyAt);
            ar.require(r.id != 0 && r.id < m.nextId && std::isfinite(r.hp) && std::isfinite(r.fuel), "the save file has a bad mount call");
        });
        ar.value("askAt", m.askAt);
        ar.list("runs", m.runs, [&](CallRun& r) {
            ar.value("mount", r.mount);
            ar.value("animal", r.animal);
            ar.value("craft", r.craft);
            ar.value("caller", r.caller);
            ar.value("leaving", r.leaving);
            ar.list("way", r.way, [&](std::pair<float, float>& p) {
                ar.value("x", p.first);
                ar.value("y", p.second);
                ar.require(std::isfinite(p.first) && std::isfinite(p.second), "the save file has a bad mount call");
            });
            ar.value("next", r.next);
            ar.value("aimedX", r.aimedX);
            ar.value("aimedY", r.aimedY);
            ar.value("pace", r.pace);
            ar.value("stuck", r.stuck);
            ar.value("backing", r.backing);
            ar.value("tries", r.tries);
            ar.value("waited", r.waited);
            ar.value("since", r.since);
            ar.value("planAt", r.planAt);
            ar.require(!r.way.empty() && r.next >= 1 && r.next <= r.way.size() && std::isfinite(r.aimedX) &&
                           std::isfinite(r.aimedY) && std::isfinite(r.pace),
                       "the save file has a bad mount call");
        });
        saveParts(ar, "own", e, &SaveEntity::ownMount, [&](OwnMount& o) {
            ar.value("mount", o.mount);
            ar.value("former", o.former);
            ar.value("serial", o.serial);
            ar.value("look", o.look);
            ar.value("female", o.female);
        });
    });
    ar.section("thrown", 3, [&] {  // bodies in the air, in a beast's jaws, struck by a vehicle (docs/design/thrown-bodies.md)
        saveParts(ar, "thrown", e, &SaveEntity::thrown, [&](Thrown& t) {
            ar.value("vx", t.vx);
            ar.value("vy", t.vy);
            ar.value("vz", t.vz);
            ar.value("z", t.z);
            ar.value("cause", t.cause);
            ar.value("by", t.by);
            ar.value("last", t.last);
            ar.value("steps", t.steps);
            ar.value("still", t.still);
            ar.value("bounces", t.bounces);
            ar.require(std::isfinite(t.vx) && std::isfinite(t.vy) && std::isfinite(t.vz) && std::isfinite(t.z) &&
                           static_cast<int>(t.cause) <= static_cast<int>(ThrowCause::Wind),
                       "the save file has a bad thrown body");
        });
        saveParts(ar, "held", e, &SaveEntity::held, [&](Held& h) {
            ar.value("by", h.by);
            ar.value("z", h.z);
            if (ar.sectionVersion() >= 2) {
                ar.value("flown", h.flown);  // in a flyer's feet (flight.md)
            }
            if (ar.sectionVersion() >= 3) {
                ar.value("mind", h.mind);  // held up by an ability (abilities.md)
            }
            ar.require(std::isfinite(h.z), "the save file has a bad held body");
        });
        saveParts(ar, "grabs", e, &SaveEntity::grab, [&](Grab& g) {
            ar.value("prey", g.prey);
            ar.value("step", g.step);
            ar.value("readyAt", g.readyAt);
            ar.value("caught", g.caught);
            ar.value("health", g.health);
            ar.value("slide", g.slide);
            ar.require(g.step >= 0 && g.step < 100000 && std::isfinite(g.health) && std::isfinite(g.slide), "the save file has a bad grab");
        });
        saveParts(ar, "runDowns", e, &SaveEntity::runDown, [&](RunDown& r) { ar.value("until", r.until); });
        saveParts(ar, "checked", e, &SaveEntity::checked, [&](Checked& c) {
            ar.value("keep", c.keep);
            ar.require(std::isfinite(c.keep) && c.keep >= 0.0f, "the save file has a bad pace");
        });
    });
    ar.section("eggLaying", 1, [&] {  // women who lay eggs (docs/design/egg-laying.md)
        saveParts(ar, "eggClocks", e, &SaveEntity::eggClock, [&](EggClock& c) {
            ar.value("laidAt", c.laidAt);
            ar.value("wokeAt", c.wokeAt);
            ar.value("tryAt", c.tryAt);
            ar.value("egg", c.egg);
        });
    });
    ar.section("lurkers", 1, [&] {  // monsters lying in wait (docs/design/haunts.md)
        saveParts(ar, "lurkers", e, &SaveEntity::lurker, [&](Lurker& l) {
            ar.value("until", l.until);
            ar.value("wakes", l.wakes);
            ar.value("side", l.side);
        });
    });
    ar.section("rifts", 1, [&] {  // holes in the ground, and what is climbing out of them (docs/design/void-rift.md)
        ar.list("open", d.rifts.rifts, [&](Rift& r) {
            ar.value("id", r.id);
            ar.text("def", r.def);
            ar.value("caster", r.caster);
            ar.value("side", r.side);
            ar.value("x", r.x);
            ar.value("y", r.y);
            ar.value("z", r.z);
            ar.value("level", r.level);
            ar.value("hole", r.hole);
            ar.value("reach", r.reach);
            ar.value("lasts", r.lasts);
            ar.value("points", r.points);
            ar.value("age", r.age);
            ar.value("next", r.next);
            ar.value("came", r.came);
            ar.value("shutAt", r.shutAt);
            ar.list("only", r.only, [&](std::string& who) { ar.text("thing", who); });
            ar.require(std::isfinite(r.x + r.y + r.z + r.hole + r.reach + r.points) && r.hole > 0.0f && r.reach > 0.0f && r.reach < 60.0f && r.level >= 0 && r.level < Map::kAllLevels && r.age >= 0,
                       "the save file has a bad rift");
            ar.list("cells", r.cells, [&](uint8_t& cell) { ar.value("in", cell); });
            const int wide = 2 * r.half() + 1;
            ar.require(r.cells.size() == static_cast<size_t>(wide * wide), "the save file has a bad rift");
        });
        ar.value("next", d.rifts.next);
        saveParts(ar, "climbers", e, &SaveEntity::climber, [&](RiftClimber& c) {
            ar.value("rift", c.rift);
            ar.value("side", c.side);
            ar.value("step", c.step);
            ar.value("steps", c.steps);
            ar.value("floats", c.floats);
            ar.value("falls", c.falls);
            ar.value("x", c.x);
            ar.value("y", c.y);
            ar.value("dx", c.dx);
            ar.value("dy", c.dy);
            ar.value("away", c.away);
            ar.value("way", c.way);
            ar.value("depth", c.depth);
            ar.require(c.steps > 0 && c.step >= 0 && c.step <= c.steps && std::isfinite(c.x + c.y + c.dx + c.dy + c.away + c.way + c.depth), "the save file has a bad climber");
        });
    });
    ar.section("wallRun", 1, [&] {  // creatures on walls and roofs (docs/design/wall-running.md)
        saveParts(ar, "wallRun", e, &SaveEntity::wallRunner, [&](WallRunner& r) {
            const auto point = [&](WallPoint& p) {
                ar.value("x", p.x);
                ar.value("y", p.y);
                ar.value("z", p.z);
                ar.value("nx", p.nx);
                ar.value("ny", p.ny);
                ar.value("nz", p.nz);
                ar.value("leap", p.leap);
                ar.require(std::isfinite(p.x + p.y + p.z + p.nx + p.ny + p.nz), "the save file has a bad wall runner");
            };
            ar.value("move", r.move);
            ar.value("step", r.step);
            point(r.at);
            ar.value("lift", r.lift);
            ar.value("fx", r.fx);
            ar.value("fy", r.fy);
            ar.value("fz", r.fz);
            ar.value("vx", r.vx);
            ar.value("vy", r.vy);
            ar.value("vz", r.vz);
            ar.list("way", r.way, point);
            ar.value("next", r.next);
            point(r.from);
            point(r.to);
            ar.value("leapSteps", r.leapSteps);
            ar.value("strikes", r.strikes);
            ar.value("prey", r.prey);
            ar.value("aimX", r.aimX);
            ar.value("aimY", r.aimY);
            ar.value("thinkAt", r.thinkAt);
            ar.value("perchAt", r.perchAt);
            ar.value("landedAt", r.landedAt);
            ar.value("leaps", r.leaps);
            ar.require(static_cast<int>(r.move) < kWallMoves && r.next >= 0 && static_cast<size_t>(r.next) <= r.way.size() && r.leapSteps >= 0 &&
                           r.leapSteps < 1000 && (r.move != WallMove::Leap || static_cast<size_t>(r.next) < r.way.size()) &&
                           std::isfinite(r.lift + r.fx + r.fy + r.fz + r.vx + r.vy + r.vz + r.aimX + r.aimY),
                       "the save file has a bad wall runner");
        });
    });
    ar.section("gaze", 1, [&] {  // creatures that hurt with a look (docs/design/onlooker.md)
        saveParts(ar, "gaze", e, &SaveEntity::gazer, [&](Gazer& g) {
            ar.list("eyes", g.eyes, [&](GazeEye& eye) {
                ar.value("stalk", eye.stalk);
                ar.value("kind", eye.kind);
                ar.value("phase", eye.phase);
                ar.value("step", eye.step);
                ar.value("target", eye.target);
                ar.value("x", eye.x);
                ar.value("y", eye.y);
                ar.value("z", eye.z);
                ar.value("endX", eye.endX);
                ar.value("endY", eye.endY);
                ar.value("endZ", eye.endZ);
                ar.value("struck", eye.struck);
                ar.value("landed", eye.landed);
                ar.require(eye.stalk >= 0 && static_cast<int>(eye.kind) < kRayKinds && static_cast<int>(eye.phase) < 2 &&
                               std::isfinite(eye.x + eye.y + eye.z + eye.endX + eye.endY + eye.endZ),
                           "the save file has a bad look");
            });
            ar.value("nextAt", g.nextAt);
            ar.value("closeAt", g.closeAt);
            ar.value("farAt", g.farAt);
            ar.value("lastKind", g.lastKind);
            ar.value("looks", g.looks);
        });
    });
    ar.section("flight", 3, [&] {  // creatures on their own wings (docs/design/flight.md)
        saveParts(ar, "flight", e, &SaveEntity::flight, [&](Flight& f) {
            ar.value("phase", f.phase);
            ar.value("step", f.step);
            ar.value("z", f.z);
            ar.value("lift", f.lift);
            ar.value("vx", f.vx);
            ar.value("vy", f.vy);
            ar.value("vz", f.vz);
            ar.value("yaw", f.yaw);
            ar.value("bank", f.bank);
            ar.value("flap", f.flap);
            ar.value("beat", f.beat);
            ar.value("spread", f.spread);
            ar.value("stamina", f.stamina);
            ar.value("goalX", f.goalX);
            ar.value("goalY", f.goalY);
            ar.value("goalZ", f.goalZ);
            ar.value("goalLevel", f.goalLevel);
            ar.value("speed", f.speed);
            ar.value("circle", f.circle);
            ar.value("way", f.way);
            ar.value("attack", f.attack);
            ar.value("target", f.target);
            ar.value("aimX", f.aimX);
            ar.value("aimY", f.aimY);
            ar.value("aimZ", f.aimZ);
            ar.value("struck", f.struck);
            ar.value("blow", f.blow);
            ar.value("blowAt", f.blowAt);
            ar.value("prey", f.prey);
            ar.value("hitPoints", f.hitPoints);
            ar.value("gripHurt", f.gripHurt);
            ar.value("readyAt", f.readyAt);
            ar.value("dropAt", f.dropAt);
            if (ar.sectionVersion() >= 2) {  // the second it takes to get a hold, and the slow climb after it
                ar.value("gripUntil", f.gripUntil);
                ar.value("heavyUntil", f.heavyUntil);
            }
            if (ar.sectionVersion() >= 3) {
                ar.value("layAt", f.layAt);  // putting down whom it carries in its arms
            }
            ar.value("stones", f.stones);
            ar.value("falter", f.falter);
            ar.value("attacks", f.attacks);
            if (ar.sectionVersion() >= 2) {
                ar.value("tripX", f.trip.x);
                ar.value("tripY", f.trip.y);
                ar.value("tripLevel", f.trip.level);
                ar.require(f.trip.level >= 0 && f.trip.level <= Map::kSkyLevel && std::abs(f.trip.x) < 100000 && std::abs(f.trip.y) < 100000, "the save file has a bad flight");
            }
            ar.require(static_cast<int>(f.phase) < kFlightPhases && static_cast<int>(f.attack) < kFlightAttacks && static_cast<int>(f.blow) < kFlightAttacks && std::isfinite(f.z) &&
                           std::isfinite(f.lift) && std::isfinite(f.vx) && std::isfinite(f.vy) && std::isfinite(f.vz) &&
                           std::isfinite(f.yaw) && std::isfinite(f.bank) && std::isfinite(f.stamina) && std::isfinite(f.goalX) &&
                           std::isfinite(f.goalY) && std::isfinite(f.goalZ) && std::isfinite(f.speed) && std::isfinite(f.circle) &&
                           f.goalLevel >= 0 && f.goalLevel <= Map::kSkyLevel && (f.way == 1 || f.way == -1),
                       "the save file has a bad flyer");
        });
    });
    ar.section("gliders", 1, [&] {  // under gliders and parachutes (docs/design/gliders.md)
        ar.list("tunes", d.glideTunes, [&](GlideTune& t) {
            ar.text("key", t.key);
            ar.value("value", t.value);
        });
        saveParts(ar, "gliding", e, &SaveEntity::gliding, [&](Gliding& g) {
            ar.value("phase", g.phase);
            ar.value("step", g.step);
            ar.value("item", g.item);
            ar.value("z", g.z);
            ar.value("lift", g.lift);
            ar.value("vx", g.vx);
            ar.value("vy", g.vy);
            ar.value("vz", g.vz);
            ar.value("air", g.air);
            ar.value("sink", g.sink);
            ar.value("yaw", g.yaw);
            ar.value("bank", g.bank);
            ar.value("lean", g.lean);
            ar.value("open", g.open);
            ar.value("wantX", g.wantX);
            ar.value("wantY", g.wantY);
            ar.value("wantLean", g.wantLean);
            ar.value("byHand", g.byHand);
            ar.value("hasGoal", g.hasGoal);
            ar.value("goalX", g.goalX);
            ar.value("goalY", g.goalY);
            ar.value("goalZ", g.goalZ);
            ar.value("openBelow", g.openBelow);
            ar.value("openAfter", g.openAfter);
            ar.value("runs", g.runs);
            ar.value("way", g.way);
            ar.require(static_cast<int>(g.phase) < kGlidePhases && (g.way == 1 || g.way == -1) &&
                           std::isfinite(g.z + g.lift + g.vx + g.vy + g.vz + g.air + g.sink + g.yaw + g.bank + g.lean + g.open) &&
                           std::isfinite(g.wantX + g.wantY + g.wantLean + g.goalX + g.goalY + g.goalZ + g.openBelow),
                       "the save file has a bad glider");
        });
    });

    ar.section("dread", 1, [&] {  // psychic screams under way, and whoever is out of their mind with fear (docs/design/abilities.md)
        ar.list("waves", d.dread.waves, [&](DreadWave& w) {
            ar.value("id", w.id);
            ar.value("caster", w.caster);
            ar.text("ability", w.ability);
            ar.value("x", w.x);
            ar.value("y", w.y);
            ar.value("z", w.z);
            ar.value("dx", w.dx);
            ar.value("dy", w.dy);
            ar.value("dz", w.dz);
            ar.value("level", w.level);
            ar.value("age", w.age);
            ar.list("met", w.met, [&](Entity& whom) { ar.value("whom", whom); });
            ar.require(w.level >= 0 && w.level < Map::kAllLevels && w.age >= 0 && std::isfinite(w.x + w.y + w.z + w.dx + w.dy + w.dz), "the save file has a bad scream");
        });
        ar.value("next", d.dread.next);
        saveParts(ar, "terrified", e, &SaveEntity::terrified, [&](Terrified& t) {
            ar.value("stepsLeft", t.stepsLeft);
            ar.value("stepsMost", t.stepsMost);
            ar.value("flinch", t.flinch);
            ar.value("cowers", t.cowers);
            ar.value("fromX", t.fromX);
            ar.value("fromY", t.fromY);
            ar.value("runLeft", t.runLeft);
            ar.require(std::isfinite(t.fromX + t.fromY + t.runLeft), "the save file has a bad fright");
        });
    });

    ar.section("levitation", 1, [&] {  // whom the flight spell holds up (docs/design/abilities.md "Flight")
        saveParts(ar, "levitating", e, &SaveEntity::levitating, [&](Levitating& l) {
            ar.text("ability", l.ability);
            ar.value("phase", l.phase);
            ar.value("step", l.step);
            ar.value("left", l.left);
            ar.value("most", l.most);
            ar.value("z", l.z);
            ar.value("lift", l.lift);
            ar.value("room", l.room);
            ar.value("vx", l.vx);
            ar.value("vy", l.vy);
            ar.value("vz", l.vz);
            ar.value("wantX", l.wantX);
            ar.value("wantY", l.wantY);
            ar.value("wantZ", l.wantZ);
            ar.value("fast", l.fast);
            ar.require(static_cast<int>(l.phase) <= static_cast<int>(LevitatePhase::Sink) && l.left >= 0 && l.most >= 0 &&
                           std::isfinite(l.z + l.lift + l.room + l.vx + l.vy + l.vz + l.wantX + l.wantY + l.wantZ),
                       "the save file has a bad flight spell");
        });
    });

    ar.section("wings", 1, [&] {  // wings hurt or torn off (docs/design/flight.md "Losing a wing")
        saveParts(ar, "wings", e, &SaveEntity::wings, [&](Wings& w) {
            ar.value("leftHurt", w.hurt[0]);
            ar.value("rightHurt", w.hurt[1]);
            ar.value("leftLost", w.lost[0]);
            ar.value("rightLost", w.lost[1]);
            ar.value("hurtAt", w.hurtAt);
            ar.value("hits", w.hits);
            ar.require(std::isfinite(w.hurt[0]) && std::isfinite(w.hurt[1]) && w.hurt[0] >= 0.0f && w.hurt[1] >= 0.0f, "the save file has bad wings");
        });
    });
    ar.section("nests", 1, [&] {  // nests of a people that lives on the map (docs/design/harpies.md)
        ar.list("nests", d.nests, [&](Nest& n) {
            ar.value("id", n.id);
            ar.value("x", n.cell.x);
            ar.value("y", n.cell.y);
            ar.value("level", n.cell.level);
            ar.value("z", n.z);
            ar.value("radius", n.radius);
            ar.value("home", n.home);
            ar.list("out", n.out, [&](Entity& e2) { ar.value(nullptr, e2); });
            ar.list("captives", n.captives, [&](Entity& e2) { ar.value(nullptr, e2); });
            ar.value("nearAt", n.nearAt);
            ar.value("growAt", n.growAt);
            ar.value("known", n.known);
            ar.require(n.home >= 0 && n.home < 1000 && n.cell.level >= 0 && n.cell.level <= Map::kSkyLevel && std::isfinite(n.z) && std::isfinite(n.radius), "the save file has a bad nest");
        });
    });
    ar.section("skyTops", 1, [&] {  // what was felled and built up on the floating rocks (docs/design/sky-rocks.md)
        ar.list("trees", d.topTrees, [&](SkyTreeRecord& t) {
            ar.value("tree", t.tree);
            ar.value("damage", t.damage);
        });
        const auto pairs = [&](const char* name, std::vector<std::array<int, 2>>& of) {
            ar.list(name, of, [&](std::array<int, 2>& p) {
                ar.value("at", p[0]);
                ar.value("cm", p[1]);
                ar.require(p[1] > -100000 && p[1] < 1000000, "the save file has bad ground on a floating rock");
            });
        };
        pairs("corners", d.topCorners);
        pairs("cells", d.topCells);
    });
    ar.section("aircraft", 8, [&] {  // flying machines (docs/design/aircraft.md)
        ar.value("nextId", d.aircraft.nextId);
        ar.list("aircraft", d.aircraft.aircraft, [&](Aircraft& a) { saveMachine(ar, a, ar.sectionVersion()); });
    });
    ar.section("workFlights", 1, [&] {  // craft taken up to the floating tops (docs/design/sky-rocks.md)
        const auto place = [&](CellPos& c, const char* what) { ar.require(c.x >= -1 && c.y >= -1 && c.level >= 0 && c.level <= Map::kSkyLevel, what); };
        ar.list("flights", d.workFlights.flights, [&](WorkFlight& f) {
            ar.value("craft", f.craft);
            ar.value("stage", f.stage);
            ar.require(static_cast<int>(f.stage) <= static_cast<int>(WorkFlightStage::Landing), "the save file has a bad work flight");
            ar.value("since", f.since);
            ar.group("pad", [&] { saveCell(ar, f.pad); });
            place(f.pad, "the save file has a bad work flight");
            ar.value("yaw", f.yaw);
            ar.value("up", f.up);
            ar.value("next", f.next);
            ar.list("way", f.way, [&](std::array<float, 3>& w) {
                ar.value("x", w[0]);
                ar.value("y", w[1]);
                ar.value("z", w[2]);
                ar.require(std::isfinite(w[0]) && std::isfinite(w[1]) && std::isfinite(w[2]), "the save file has a bad work flight");
            });
            ar.require(f.next >= 0 && f.next < static_cast<int>(f.way.size()), "the save file has a bad work flight");
        });
        ar.list("pads", d.workFlights.pads, [&](CraftPad& p) {
            ar.group("cell", [&] { saveCell(ar, p.cell); });
            ar.value("radius", p.radius);
            place(p.cell, "the save file has a bad landing place");
        });
        ar.value("padsAt", d.workFlights.padsAt);
        ar.list("bases", d.workFlights.bases, [&](CraftBase& b) {
            ar.value("craft", b.craft);
            ar.value("x", b.x);
            ar.value("y", b.y);
            ar.value("yaw", b.yaw);
            ar.require(std::isfinite(b.x) && std::isfinite(b.y) && std::isfinite(b.yaw), "the save file has a bad parking place");
        });
        ar.value("fetcher", d.workFlights.fetcher);
        ar.value("fetched", d.workFlights.fetched);
        saveParts(ar, "fares", e, &SaveEntity::fare, [&](CraftFare& f) {
            ar.value("craft", f.craft);
            ar.value("seat", f.seat);
            ar.group("to", [&] { saveCell(ar, f.to); });
            ar.value("since", f.since);
            ar.value("job", f.job);
            ar.value("lift", f.lift);
            ar.require(std::isfinite(f.lift), "the save file has a bad seat aboard");
        });
        saveParts(ar, "stranded", e, &SaveEntity::stranded, [&](Stranded& s) {
            ar.value("since", s.since);
            ar.value("told", s.told);
        });
    });
    ar.section("parkour", 3, [&] {  // vaults, climbs and falls under way, and standing on tops (docs/design/parkour.md)
        saveParts(ar, "traverse", e, &SaveEntity::traverse, [&](Traverse& t) { saveTraversePart(ar, t); });
        saveParts(ar, "perch", e, &SaveEntity::perch, [&](Perch& p) {
            ar.value("z", p.z);
            ar.require(std::isfinite(p.z), "the save file has a bad perch");
        });
        if (ar.sectionVersion() >= 2) {  // hanging from edges and skids (parkour.md "More moves")
            saveParts(ar, "hang", e, &SaveEntity::hang, [&](Hang& h) {
                ar.value("edgeZ", h.edgeZ);
                ar.value("fx", h.fx);
                ar.value("fy", h.fy);
                ar.value("freeHang", h.freeHang);
                ar.value("shimmy", h.shimmy);
                ar.value("started", h.started);
                ar.require(std::isfinite(h.edgeZ) && std::isfinite(h.fx) && std::isfinite(h.fy), "the save file has a bad hang");
            });
            saveParts(ar, "runMemory", e, &SaveEntity::runMemory, [&](RunMemory& m) {
                ar.value("vx", m.vx);
                ar.value("vy", m.vy);
                ar.value("steps", m.steps);
                ar.value("slow", m.slow);
                ar.require(std::isfinite(m.vx) && std::isfinite(m.vy) && m.steps >= 0 && m.slow >= 0, "the save file has a bad run");
            });
        }
        if (ar.sectionVersion() >= 3) {  // the player's jump still in the air (parkour.md "The late jump")
            saveParts(ar, "hop", e, &SaveEntity::hop, [&](Hop& h) {
                ar.value("at", h.at);
                ar.value("up", h.up);
                ar.require(std::isfinite(h.up) && h.up > 0.0f && h.up < 50.0f, "the save file has a bad jump");
            });
        }
    });
    ar.section("cover", 1, [&] {  // in cover (docs/design/take-cover.md)
        saveParts(ar, "inCover", e, &SaveEntity::inCover, [&](InCover& c) {
            ar.value("nx", c.nx);
            ar.value("ny", c.ny);
            ar.value("level", c.level);
            ar.value("low", c.low);
            ar.value("line", c.line);
            ar.value("before", c.before);
            ar.value("enterLeft", c.enterLeft);
            ar.value("fromX", c.fromX);
            ar.value("fromY", c.fromY);
            ar.value("homeX", c.homeX);
            ar.value("homeY", c.homeY);
            ar.value("peek", c.peek);
            ar.value("peekSteps", c.peekSteps);
            ar.value("aiming", c.aiming);
            ar.value("awaySteps", c.awaySteps);
            ar.value("slide", c.slide);
            ar.value("slid", c.slid);
            ar.require(std::abs(c.nx) + std::abs(c.ny) == 1 && c.level >= 0 && c.level < Map::kAllLevels &&
                           static_cast<int>(c.before) <= static_cast<int>(Stance::Prone) && c.peek >= -1 && c.peek <= 1 &&
                           c.enterLeft >= 0 && c.peekSteps >= 0 && std::isfinite(c.homeX) && std::isfinite(c.homeY),
                       "the save file has a bad cover");
        });
    });
    ar.section("pawnCarry", 1, [&] {  // a downed pawn lugged by hand (docs/design/pawn-carry.md)
        saveParts(ar, "handCarry", e, &SaveEntity::handCarry, [&](HandCarry& c) {
            ar.value("carried", c.carried);
            ar.value("phase", c.phase);
            ar.value("left", c.left);
            ar.value("bed", c.bed);
            ar.value("x", c.cell.x);
            ar.value("y", c.cell.y);
            ar.value("level", c.cell.level);
            ar.require(static_cast<int>(c.phase) >= 1 && static_cast<int>(c.phase) <= 3 && c.left >= 0, "the save file has a bad carry");
        });
        saveParts(ar, "handCarried", e, &SaveEntity::handCarried, [&](HandCarried& c) { ar.value("by", c.by); });
    });
    ar.section("executions", 2, [&] {  // executions under way, who hurt whom, how bodies lie (docs/design/executions.md)
        saveParts(ar, "executioner", e, &SaveEntity::executioner, [&](Executioner& x) {
            ar.value("victim", x.victim);
            ar.value("move", x.move);
            if (ar.sectionVersion() < 2) {  // from when there were short ones: whatever was under way is broken off
                bool slow = false;
                float hit = 0.0f;
                ar.value("slow", slow);
                ar.value("revenge", x.revenge);
                ar.value("phase", x.phase);
                ar.value("steps", x.steps);
                ar.value("beat", x.beat);
                ar.value("killed", x.killed);
                ar.value("standX", x.standX);
                ar.value("standY", x.standY);
                ar.value("faceX", x.faceX);
                ar.value("faceY", x.faceY);
                ar.value("hit", hit);
                ar.value("speed", x.speed);
                ar.value("hurt", x.hurt);
                x.move = -1;
                return;
            }
            ar.value("revenge", x.revenge);
            ar.value("phase", x.phase);
            ar.value("turned", x.turned);
            ar.value("joined", x.joined);
            ar.value("steps", x.steps);
            ar.value("beat", x.beat);
            ar.value("killed", x.killed);
            ar.value("standX", x.standX);
            ar.value("standY", x.standY);
            ar.value("faceX", x.faceX);
            ar.value("faceY", x.faceY);
            ar.value("slideX", x.slideX);
            ar.value("slideY", x.slideY);
            ar.value("slide", x.slide);
            ar.value("slideOver", x.slideOver);
            ar.value("speed", x.speed);
            ar.value("hurt", x.hurt);
            ar.require(static_cast<int>(x.phase) <= static_cast<int>(ExecutionPhase::Turn) && x.steps >= 0 && x.beat >= 0 && x.move >= -1 && x.slide >= 0 && x.slide < 100 && x.slideOver >= 1 && x.slideOver < 100 &&
                           std::isfinite(x.standX) && std::isfinite(x.standY) && std::isfinite(x.slideX) && std::isfinite(x.slideY) && std::isfinite(x.speed),
                       "the save file has a bad execution");
        });
        saveParts(ar, "victim", e, &SaveEntity::executionVictim, [&](ExecutionVictim& x) {
            ar.value("by", x.by);
            ar.value("temper", x.temper);
            ar.value("struck", x.struck);
            ar.require(static_cast<int>(x.temper) <= static_cast<int>(ExecutionTemper::Silent), "the save file has a bad execution");
        });
        saveParts(ar, "grudges", e, &SaveEntity::grudges, [&](Grudges& g) {
            ar.value("a", g.by[0]);
            ar.value("b", g.by[1]);
            ar.value("c", g.by[2]);
            ar.value("d", g.by[3]);
        });
        saveParts(ar, "lies", e, &SaveEntity::bodyLies, [&](BodyLies& b) {
            ar.value("headX", b.headX);
            ar.value("headY", b.headY);
            ar.value("onBack", b.onBack);
            ar.value("ahead", b.ahead);
            ar.value("right", b.right);
            ar.value("height", b.height);
        });
    });
    ar.section("gearChoice", 1, [&] {  // weapon locks and kinds, self-tending, clothes' hidden owners (docs/design/gear-choice.md)
        saveParts(ar, "choice", e, &SaveEntity::gearChoice, [&](GearChoice& g) {
            ar.value("locked", g.lockedSlots);
            ar.value("kinds", g.weaponKinds);
            ar.value("selfTend", g.selfTend);
            ar.require(g.lockedSlots < (1u << kWeaponSlotCount) && g.weaponKinds <= kAllWeaponKinds, "the save file has a bad gear choice");
        });
        saveParts(ar, "owner", e, &SaveEntity::apparelOwner, [&](ApparelOwner& o) { ar.value("pawn", o.pawn); });
    });
    ar.section("grime", 1, [&] {  // dirt and blood on bodies, clothes and weapons (docs/design/grime.md)
        ar.list("pawns", d.grime.pawns, [&](GrimeState::Entry& g) {
            ar.value("pawn", g.pawn);
            ar.value("dirtLegs", g.dirtLegs);
            ar.value("dirtBody", g.dirtBody);
            ar.value("blood", g.blood);
            ar.value("weaponBlood", g.weaponBlood);
            ar.text("bloodKind", g.bloodKind);
            ar.text("weaponKind", g.weaponKind);
            ar.value("bloodAt", g.bloodAt);
            ar.value("weaponAt", g.weaponAt);
            ar.value("lastX", g.lastX);
            ar.value("lastY", g.lastY);
            ar.value("lastLevel", g.lastLevel);
        });
    });
    ar.section("baseWear", 1, [&] {  // stains, moss, scuffs, soot and paths (docs/design/base-wear.md)
        ar.value("wetSpell", d.baseWear.wetSpell);
        ar.list("pieces", d.baseWear.pieces, [&](BaseWearState::Piece& p) {
            ar.value("at", p.key);
            ar.value("thing", p.marks.thing);
            ar.value("stain", p.marks.stain);
            ar.value("moss", p.marks.moss);
            ar.value("touch", p.marks.touch);
            ar.value("soot", p.marks.soot);
        });
        ar.list("ground", d.baseWear.ground, [&](BaseWearState::Ground& g) {
            ar.value("at", g.key);
            ar.value("tread", g.wear.tread);
            ar.value("soot", g.wear.soot);
        });
        ar.list("roofs", d.baseWear.roofs, [&](BaseWearState::RoofAge& r) {
            ar.value("at", r.key);
            ar.value("age", r.age);
        });
        ar.list("walkers", d.baseWear.walkers, [&](BaseWearState::Walker& w) {
            ar.value("pawn", w.pawn);
            ar.value("at", w.key);
        });
    });
    ar.section("windows", 1, [&] {  // windows in walls (docs/design/windows.md); the wall's footprint keeps its height
        saveParts(ar, "window", e, &SaveEntity::window, [&](Window& w) { ar.value("broken", w.broken); });
    });
    ar.section("workHere", 1, [&] {  // right click "work here" orders (docs/design/jobs.md)
        saveParts(ar, "forcedWork", e, &SaveEntity::forcedWork, [&](SaveForcedWork& f) {
            ar.group("anchor", [&] { saveCell(ar, f.anchor); });
            ar.text("workType", f.workType);
            ar.text("prefer", f.prefer);
            ar.value("growingZone", f.growingZone);
        });
        saveParts(ar, "noRepair", e, &SaveEntity::noRepair, [&](SaveMark&) {});
        saveParts(ar, "movePlan", e, &SaveEntity::movePlan, [&](MovePlan& m) {
            ar.group("to", [&] { saveCell(ar, m.to); });
            ar.value("rot", m.rot);
            ar.require(static_cast<int>(m.rot) <= static_cast<int>(Rot4::West), "the save file has a bad rotation");
        });
    });
    ar.section("owners", 1, [&] {  // buildings that aren't the colony's (wreckage, ruins, siege works)
        saveParts(ar, "unowned", e, &SaveEntity::unowned, [&](SaveMark&) {});
    });
    ar.section("sites", 6, [&] {  // places to explore (docs/design/explore-sites.md)
        saveSites(ar, d.sites);
        saveParts(ar, "siteStock", e, &SaveEntity::siteStock, [&](SiteStock& s) { saveCell(ar, s.at); });
        saveParts(ar, "sitePost", e, &SaveEntity::sitePost, [&](SaveMark&) {});
        saveParts(ar, "rigged", e, &SaveEntity::rigged, [&](Rigged& r) {
            ar.value("side", r.side);
            ar.value("source", r.source);
            ar.value("damageFactor", r.damageFactor);
            ar.value("spotted", r.spotted);
        });
        if (ar.sectionVersion() >= 2) {
            saveParts(ar, "questGuest", e, &SaveEntity::questGuest, [&](QuestGuest& g) {
                ar.value("quest", g.quest);
                ar.value("leaving", g.leaving);
                ar.value("since", g.since);
            });
        }
    });
    ar.section("storyChiefs", 1, [&] {
        saveParts(ar, "storyChief", e, &SaveEntity::storyChief, [&](StoryChief& c) {
            ar.text("faction", c.faction);
            ar.value("headTaken", c.headTaken);
        });
    });
    ar.section("storyPeople", 2, [&] {
        saveParts(ar, "storyPerson", e, &SaveEntity::storyPerson, [&](StoryPerson& p) {
            ar.text("key", p.key);
            ar.value("talked", p.talked);
            if (ar.sectionVersion() >= 2) {
                ar.value("bound", p.bound);
            }
        });
    });
    ar.section("travellers", 1, [&] {  // guests nobody orders about, and the animal one of them is after (Travellers.h)
        saveParts(ar, "houseGuest", e, &SaveEntity::houseGuest, [&](HouseGuest& g) { ar.value("quest", g.quest); });
        saveParts(ar, "questPrey", e, &SaveEntity::questPrey, [&](QuestPrey& p) {
            ar.value("quest", p.quest);
            ar.value("r", p.r);
            ar.value("g", p.g);
            ar.value("b", p.b);
        });
    });
    ar.section("clusters", 1, [&] {  // Remnant clusters (docs/design/mech-clusters.md)
        saveClusters(ar, d.clusters, d.fallDefs);
        saveParts(ar, "clusterPart", e, &SaveEntity::clusterPart, [&](ClusterPart& p) {
            ar.value("cluster", p.cluster);
            ar.value("role", p.role);
            ar.require(static_cast<int>(p.role) <= static_cast<int>(ClusterRole::Cover), "the save file has a bad cluster piece");
            ar.value("asleep", p.asleep);
            ar.group("home", [&] { saveCell(ar, p.home); });
            ar.value("dueAt", p.dueAt);
            ar.value("made", p.made);
            ar.value("lastHp", p.lastHp);
            ar.value("on", p.on);
        });
    });
    ar.section("marks", 1, [&] {  // the player's forbid and haul marks on things (sneed 2026-12-06)
        saveParts(ar, "forbidden", e, &SaveEntity::forbidden, [&](SaveMark&) {});
        saveParts(ar, "haulMarked", e, &SaveEntity::haulMarked, [&](SaveMark&) {});
    });
    ar.section("cores", 1, [&] {  // dead machines whose core was taken (sneed 2026-12-10, PawnCarry.h CoreTaken)
        saveParts(ar, "coreTaken", e, &SaveEntity::coreTaken, [&](SaveMark&) {});
    });
    ar.section("topple", 1, [&] {  // knocked-over buildings (docs/design/solids.md "Knocked over")
        saveParts(ar, "toppled", e, &SaveEntity::toppled, [&](Toppled& t) {
            ar.value("nx", t.nx);
            ar.value("ny", t.ny);
            ar.value("edge", t.edge);
            ar.value("c", t.c);
            ar.value("s", t.s);
            ar.value("step", t.step);
        });
        saveParts(ar, "uprightMarked", e, &SaveEntity::uprightMarked, [&](SaveMark&) {});
        saveParts(ar, "toppledWasOn", e, &SaveEntity::toppledWasOn, [&](SaveMark&) {});
    });
    ar.section("holes", 1, [&] {  // where buildings were struck, for the holes drawn in them (docs/design/wall-holes.md)
        saveParts(ar, "holes", e, &SaveEntity::holes, [&](BuildingHoles& h) {
            ar.list("hits", h.hits, [&](HoleHit& hit) {
                ar.value("x", hit.x);
                ar.value("y", hit.y);
                ar.value("z", hit.z);
                ar.value("hpBefore", hit.hpBefore);
                ar.value("damage", hit.damage);
                int kind = static_cast<int>(hit.kind);
                ar.value("kind", kind);
                ar.require(kind >= 0 && kind <= static_cast<int>(HoleKind::Blast), "the save file has a bad kind of hit");
                hit.kind = static_cast<HoleKind>(kind);
            });
        });
    });
    ar.section("magnet", 1, [&] {  // magnet gauntlets and landing pods (magnet-gauntlets.md, crash-landing.md)
        saveParts(ar, "magnetHold", e, &SaveEntity::magnetHold, [&](MagnetHold& h) {
            ar.value("item", h.item);
            ar.value("kg", h.kg);
        });
        saveParts(ar, "magnetFlung", e, &SaveEntity::magnetFlung, [&](MagnetFlung& f) {
            ar.value("x", f.x);
            ar.value("y", f.y);
            ar.value("z", f.z);
            ar.value("level", f.level);
            ar.value("kg", f.kg);
        });
        saveParts(ar, "magnetAdapted", e, &SaveEntity::magnetAdapted, [&](SaveMark&) {});
        saveParts(ar, "inPod", e, &SaveEntity::inPod, [&](InPod& p) {
            ar.value("pod", p.pod);
            ar.value("waitSteps", p.waitSteps);
            ar.value("stepSteps", p.stepSteps);
            ar.value("exitX", p.exitX);
            ar.value("exitY", p.exitY);
        });
        saveParts(ar, "podOpen", e, &SaveEntity::podOpen, [&](SaveMark&) {});
    });
    ar.section("mechWarfare", 1, [&] {  // machines' domes, EMP and hacking (mech-warfare.md)
        saveParts(ar, "energyShield", e, &SaveEntity::energyShield, [&](EnergyShield& dome) {
            ar.value("hp", dome.hp);
            ar.value("downLeft", dome.downLeft);
        });
        saveParts(ar, "mechAbilities", e, &SaveEntity::mechAbilities, [&](MechAbilityWait& w) {
            ar.value("pulseLeft", w.pulseLeft);
            ar.value("hackLeft", w.hackLeft);
        });
    });
    ar.section("shieldBelts", 1, [&] {  // shield belts' charge (shield-belts.md)
        saveParts(ar, "charge", e, &SaveEntity::beltCharge, [&](BeltCharge& c) {
            ar.value("fill", c.fill);
            ar.value("broken", c.broken);
            ar.value("raise", c.raise);
        });
    });
    ar.section("mechMoves", 1, [&] {  // war machines' own moves and the commanders called so far (mech-moves.md)
        saveParts(ar, "moves", e, &SaveEntity::mechMove, [&](MechMove& m) {
            ar.value("move", m.move);
            ar.require(m.move >= -1 && m.move < static_cast<int>(kMostMechMoves), "the save file has a bad machine move");
            ar.value("step", m.step);
            ar.value("serial", m.serial);
            ar.value("other", m.other);
            ar.value("dirX", m.dirX);
            ar.value("dirY", m.dirY);
            ar.value("aimX", m.aimX);
            ar.value("aimY", m.aimY);
            ar.value("aimZ", m.aimZ);
            ar.value("target", m.target);
            ar.value("rest", m.rest);
            ar.value("age", m.age);
            ar.value("struck", m.struck);
            for (int& w : m.wait) {
                ar.value("wait", w);
            }
            for (int& c : m.charges) {
                ar.value("charges", c);
            }
        });
        saveParts(ar, "wrecks", e, &SaveEntity::mechWreck, [&](MechWreck& w) { ar.value("fellAt", w.fellAt); });
        ar.list("bosses", d.clusters.bosses, [&](ClusterState::Boss& b) {
            ar.text("def", b.def);
            ar.value("called", b.called);
            ar.value("fallen", b.fallen);
        });
    });
    ar.section("squads", 2, [&] {  // the RTS command layer (docs/design/squads.md)
        saveSquads(ar, d.squads);
    });
    ar.section("party", 1, [&] {  // who goes along with the player (docs/design/party.md)
        PartyState& s = d.party;
        ar.value("called", s.called);
        ar.list("trail", s.trail, [&](CellPos& c) { saveCell(ar, c); });
        ar.value("camped", s.camped);
        ar.value("campX", s.campX);
        ar.value("campY", s.campY);
        ar.value("campLevel", s.campLevel);
        ar.value("campAt", s.campAt);
        ar.value("attackAt", s.attackAt);
        ar.value("fightAt", s.fightAt);
        ar.value("fighting", s.fighting);
        ar.value("copy", s.copy);
        ar.text("copyDef", s.copyDef);
        ar.text("copyWork", s.copyWork);
        ar.group("copyCell", [&] { saveCell(ar, s.copyCell); });
        ar.value("copyAt", s.copyAt);
        ar.require(s.copy <= JobType::Last, "the save file has a bad party");
        saveParts(ar, "members", e, &SaveEntity::party, [&](PartyMember& m) {
            ar.value("in", m.in);
            ar.value("order", m.order);
            ar.value("groups", m.groups);
            ar.group("post", [&] { saveCell(ar, m.post); });
            ar.value("with", m.with);
            ar.value("low", m.low);
            ar.value("ride", m.ride);
            ar.value("fight", m.fight);
            ar.value("behind", m.behind);
            ar.value("hurry", m.hurry);
            ar.value("slot", m.slot);
            ar.group("to", [&] { saveCell(ar, m.to); });
            ar.group("mark", [&] { saveCell(ar, m.mark); });
            ar.value("carry", m.carry);
            ar.require(static_cast<int>(m.order) <= static_cast<int>(PartyOrder::Wait) && m.groups < 512, "the save file has a bad party member");
        });
    });
    ar.section("commander", 2, [&] {  // armies under a commander (docs/design/commander.md)
        saveCommander(ar, d.commander);
    });
    ar.section("mounds", 1, [&] {  // what brood mounds have heard, digs, the order against one, insects' paths (docs/design/monsters.md)
        saveMounds(ar, d.mounds);
        saveParts(ar, "tracks", e, &SaveEntity::track, [&](InsectTrack& t) {
            ar.value("task", t.task);
            ar.value("phase", t.phase);
            ar.require(static_cast<int>(t.task) <= static_cast<int>(TrackTask::Home) && static_cast<int>(t.phase) <= static_cast<int>(TrackPhase::Break),
                       "the save file has a bad insect path");
            ar.value("pathSlot", t.path.slot);
            ar.value("pathSerial", t.path.serial);
            ar.group("goal", [&] { saveCell(ar, t.goal); });
            ar.value("blocker", t.blocker);
            ar.value("again", t.again);
        });
    });
    ar.section("skyTown", 1, [&] { ar.text("style", d.skyTown); });
    ar.section("lair", 1, [&] {  // the great insect lair: whether this map has one, and who lives in it (docs/design/insect-lair.md)
        LairState& s = d.lair;
        ar.value("on", d.insectLair);
        ar.group("at", [&] { saveCell(ar, d.lairAt); });
        ar.value("found", s.found);
        ar.value("entered", s.entered);
        ar.value("filled", s.filled);
        ar.value("cleared", s.cleared);
        ar.value("queen", s.queen);
        ar.value("points", s.points);
        ar.value("garrison", s.garrison);
        ar.value("nextHatch", s.nextHatch);
        ar.value("nextCall", s.nextCall);
        ar.list("brood", s.brood, [&](Entity& member) { ar.value(nullptr, member); });
    });
    ar.section("caves", 1, [&] {  // what blasts and picks did underground (docs/design/insect-lair.md "Everything breaks")
        std::vector<int> cells;
        std::vector<int> amounts;
        for (const auto& [cell, amount] : d.mineables.scars) {
            cells.push_back(cell);
            amounts.push_back(amount);
        }
        ar.value("kept", d.mineables.cavesKept);
        ar.list("cells", cells, [&](int& v) { ar.value(nullptr, v); });
        ar.list("scars", amounts, [&](int& v) { ar.value(nullptr, v); });
        ar.require(cells.size() == amounts.size(), "the save file's cave scars don't match");
        d.mineables.scars.clear();
        for (size_t i = 0; i < std::min(cells.size(), amounts.size()); ++i) {
            ar.require(amounts[i] > 0 && amounts[i] <= 255, "the save file has a bad cave scar");
            d.mineables.scars[cells[i]] = static_cast<uint8_t>(std::clamp(amounts[i], 0, 255));
        }
    });
    ar.section("danger", 1, [&] {  // each side's danger map (docs/design/danger-paths.md)
        ar.value("changes", d.danger.changes);
        ar.list("maps", d.danger.maps, [&](DangerSavedMap& m) {
            ar.value("faction", m.faction);
            ar.list("blocks", m.blocks, [&](uint32_t& b) { ar.value(nullptr, b); });
            ar.list("values", m.values, [&](uint8_t& v) {
                uint32_t wide = v;
                ar.value(nullptr, wide);
                ar.require(wide <= 255, "the save file has a bad danger value");
                v = static_cast<uint8_t>(wide);
            });
        });
    });
    ar.section("assault", 1, [&] {  // the colony attacking a settlement (docs/design/assault.md)
        AssaultState& a = d.assault;
        ar.value("phase", a.phase);
        ar.require(static_cast<int>(a.phase) <= static_cast<int>(AssaultPhase::Withdrawn), "the save file has a bad assault");
        ar.text("faction", a.faction);
        ar.value("visit", a.visit);
        ar.group("centre", [&] { saveCell(ar, a.centre); });
        ar.value("radius", a.radius);
        ar.value("startedAt", a.startedAt);
        ar.value("endedAt", a.endedAt);
        ar.value("nextThink", a.nextThink);
        ar.value("line", a.line);
        ar.require(a.line >= 0 && a.line < kAssaultLines, "the save file has a bad assault line");
        ar.value("defendersAtStart", a.defendersAtStart);
        ar.value("lineStrength", a.lineStrength);
        ar.value("routed", a.routed);
        ar.value("attackEdge", a.attackEdge);
        ar.value("reinforcementsCalled", a.reinforcementsCalled);
        const auto point = [&](AssaultHoldPoint& p) {
            ar.group("cell", [&] { saveCell(ar, p.cell); });
            ar.value("line", p.line);
            ar.require(p.line < kAssaultLines, "the save file has a bad hold point");
        };
        ar.list("points", a.points, point);
        ar.list("extraPoints", a.extraPoints, point);
        ar.list("extraDefenders", a.extraDefenders, [&](Entity& p) { ar.value(nullptr, p); });
        ar.list("posts", a.posts, [&](AssaultPost& p) {
            ar.value("pawn", p.pawn);
            ar.value("point", p.point);
            ar.require(p.point >= -1 && p.point < static_cast<int>(a.points.size()), "the save file has a bad assault post");
        });
        ar.list("coming", a.coming, [&](AssaultArrival& c) {
            ar.text("faction", c.faction);
            ar.value("points", c.points);
            ar.value("at", c.at);
            ar.value("edge", c.edge);
            ar.value("ally", c.ally);
        });
        ar.list("squads", a.squads, [&](uint32_t& id) { ar.value(nullptr, id); });
        ar.list("alliesCalled", a.alliesCalled, [&](std::string& f) { ar.text(nullptr, f); });
        ar.list("razed", d.razedTiles, [&](int& t) { ar.value(nullptr, t); });
    });
    ar.section("allies", 1, [&] { saveAllies(ar, d.allies); });  // those who came to help (docs/design/allies.md)
    ar.section("forcedWear", 1, [&] {  // worn on the player's "Wear" order (docs/design/apparel.md)
        saveParts(ar, "forced", e, &SaveEntity::forcedWear, [&](bool& on) { ar.value("on", on); });
    });
    ar.section("biocode", 1, [&] {  // owner-locked weapons (biocode.md)
        saveParts(ar, "biocode", e, &SaveEntity::biocode, [&](Biocode& lock) { ar.value("owner", lock.owner); });
    });
    ar.section("fastTravel", 3, [&] {  // places the character can fast travel to (docs/design/fast-travel.md)
        ar.value("nextId", d.fastTravel.nextId);
        ar.value("foughtAt", d.fastTravel.foughtAt);
        ar.list("points", d.fastTravel.points, [&](TravelPoint& p) {
            ar.value("id", p.id);
            ar.value("kind", p.kind);
            ar.value("tile", p.tile);
            ar.group("cell", [&] { saveCell(ar, p.cell); });
            ar.text("name", p.name);
            ar.value("foundAt", p.foundAt);
            if (ar.sectionVersion() >= 2) {
                ar.text("key", p.key);  // a landmark's
            }
            ar.require(p.id != kBasePoint && p.id < d.fastTravel.nextId && static_cast<int>(p.kind) <= static_cast<int>(TravelPointKind::Landmark),
                       "the save file has a bad fast travel point");
        });
        if (ar.sectionVersion() >= 3) {  // 3: the way home at a quest's end
            HomeReturn& way = d.fastTravel.way;
            ar.value("wayQuest", way.quest);
            ar.value("wayStep", way.step);
            ar.list("wayTiles", way.tiles, [&](int& tile) { ar.value(nullptr, tile); });
            ar.value("walked", way.walked);
            ar.value("carried", way.carried);
            ar.value("dead", way.dead);
            ar.require(way.step >= 0, "the save file has a bad way home");
        }
    });
    ar.section("jobTitles", 1, [&] {  // the work people have done and their titles (docs/design/job-titles.md)
        saveParts(ar, "records", e, &SaveEntity::workRecord, [&](WorkRecord& record) {
            ar.list("done", record.done, [&](std::pair<std::string, float>& one) {
                ar.text("workType", one.first);
                ar.value("minutes", one.second);
                ar.require(one.second >= 0.0f && one.second < 1.0e9f, "the save file has a bad count of work done");
            });
            ar.text("title", record.title);
        });
    });
    ar.section("economy", 2, [&] {  // what the towns have in store and on the road (docs/design/economy.md)
        EconomyState& s = d.economy;
        ar.value("day", s.day);
        ar.list("markets", s.towns, [&](EconomyTown& t) {
            ar.value("tile", t.tile);
            ar.value("gone", t.gone);
            ar.list("shelves", t.shelves, [&](EconomyShelf& shelf) {
                ar.value("stock", shelf.stock);
                ar.value("push", shelf.push);
                ar.value("cause", shelf.cause);
                ar.value("from", shelf.from);
                ar.require(static_cast<int>(shelf.cause) <= static_cast<int>(PriceCause::Raided) && shelf.stock >= 0.0f, "the save file has a bad store in a town");
            });
        });
        ar.list("troubles", s.troubles, [&](EconomyTrouble& t) {
            ar.value("town", t.town);
            ar.value("kind", t.kind);
            ar.value("by", t.by);
            ar.value("until", t.until);
        });
        ar.list("freight", s.freight, [&](EconomyFreight& f) {
            ar.value("from", f.from);
            ar.value("to", f.to);
            ar.value("train", f.train);
            ar.value("arrives", f.arrives);
            ar.list("goods", f.goods, [&](std::pair<int32_t, float>& g) {
                ar.value("good", g.first);
                ar.value("amount", g.second);
            });
            if (ar.sectionVersion() >= 2) {  // they can be met on the road (convoys.md)
                ar.value("id", f.id);
                ar.value("left", f.left);
                ar.value("at", f.at);
                ar.value("held", f.held);
                ar.value("met", f.met);
                ar.value("guarded", f.guarded);
            }
        });
        if (ar.sectionVersion() >= 2) {
            ar.value("nextFreight", s.nextFreight);
        }
        ar.list("news", s.news, [&](EconomyNews& n) {
            ar.value("day", n.day);
            ar.text("text", n.text);
        });
    });
    ar.section("gatherings", 1, [&] { saveGatherings(ar, d.gatherings); });  // feasts, weddings, holidays (docs/design/gatherings.md)
    ar.section("wildlife", 1, [&] {  // the heads of wild animals round the colony (docs/design/wildlife.md)
        ar.list("kinds", d.wildlife.kinds, [&](std::string& kind) { ar.text(nullptr, kind); });
        ar.list("told", d.wildlife.told, [&](uint8_t& level) { ar.value(nullptr, level); });
        ar.value("day", d.wildlife.day);
        ar.value("trendDay", d.wildlife.trendDay);
        ar.list("tiles", d.wildlife.tiles, [&](WildTile& t) {
            ar.value("tile", t.tile);
            ar.value("counted", t.counted);
            ar.list("milli", t.milli, [&](int64_t& n) { ar.value(nullptr, n); });
            ar.list("on", t.on, [&](int32_t& n) { ar.value(nullptr, n); });
            ar.list("before", t.before, [&](int64_t& n) { ar.value(nullptr, n); });
        });
    });
    ar.section("convoys", 1, [&] { saveConvoys(ar, d.convoys); });  // goods of the towns on this map (docs/design/convoys.md)
    ar.section("decks", 1, [&] {  // a bridge stays as high as it was built, whatever was dug or drained round it since (roads-bridges.md)
        ar.list("decks", d.decks, [&](std::pair<int, float>& k) {
            ar.value("cell", k.first);
            ar.value("height", k.second);
            ar.require(k.first >= 0 && std::isfinite(k.second), "the save file has a bad bridge deck");
        });
    });
    ar.section("trains", 1, [&] {  // the trains as they last stood on the map (docs/design/railway.md)
        ar.optional("trains", d.trains, [&](TrainSystem::Saved& t) {
            ar.value("lookedAt", t.lookedAt);
            ar.value("checked", t.checked);
            ar.value("blocked", t.blocked);
            ar.list("told", t.told, [&](int& id) { ar.value(nullptr, id); });
            ar.list("blocks", t.blocks, [&](std::pair<float, float>& b) {
                ar.value("from", b.first);
                ar.value("to", b.second);
            });
        });
    });
    // A vent whose generator (or plan) is just gone has no geyser on it yet (Construction::respawnGeysers).
    ar.section("vents", 1, [&] {
        d.ventsSaved = true;
        ar.list("cells", d.geyserCells, [&](CellPos& c) { saveCell(ar, c); });
    });
    ar.section("roadTraffic", 1, [&] { saveTraffic(ar, d); });  // people on the roads, the caravans' cars (docs/design/road-traffic.md)
    ar.section("trainFolk", 1, [&] {  // the towns' people on the trains (docs/design/railway.md "Inside a carriage")
        ar.list("folk", d.trainFolk, [&](std::pair<Entity, TrainFolk>& f) {
            ar.value("pawn", f.first);
            ar.value("craft", f.second.craft);
            ar.value("visit", f.second.visit);
            ar.value("group", f.second.group);
        });
        ar.list("peopled", d.trainPeopled, [&](std::pair<uint32_t, int64_t>& p) {
            ar.value("craft", p.first);
            ar.value("until", p.second);
        });
        ar.list("stood", d.trainStood, [&](std::pair<uint32_t, int>& p) {
            ar.value("craft", p.first);
            ar.value("tile", p.second);
        });
    });
    ar.section("newcomers", 1, [&] {  // who asks to live with the colony (docs/design/newcomers.md)
        ar.value("lastDay", d.newcomers.lastDay);
        ar.list("tales", d.newcomers.tales, [&](NewcomerState::Tale& t) {
            ar.value("quest", t.quest);
            ar.text("tale", t.tale);
        });
        ar.list("told", d.newcomers.told, [&](std::string& told) { ar.text("tale", told); });
        ar.list("seekers", d.newcomers.seekers, [&](NewcomerState::Seeker& s) {
            ar.value("pawn", s.pawn);
            ar.value("dueAt", s.dueAt);
        });
    });
    // New sections go here, at the end.
}

// The file: magic, format version, the sections, then a checksum of everything before it.
std::vector<uint8_t> saveEncode(SaveData& data) {
    SaveBinaryWriter writer;
    std::vector<uint8_t>& bytes = writer.bytes();
    bytes.insert(bytes.end(), kSaveMagic, kSaveMagic + kSaveMagicSize);
    uint32_t version = kSaveFormatVersion;
    writer.value(nullptr, version);
    saveSections(writer, data);
    uint64_t checksum = saveChecksum(bytes.data(), bytes.size());
    writer.value(nullptr, checksum);
    return std::move(bytes);
}

bool saveDecode(const std::vector<uint8_t>& bytes, SaveData& out, std::string& error,
                const std::function<Entity(Entity)>* remap = nullptr) {
    const size_t headerSize = kSaveMagicSize + sizeof(uint32_t);
    if (bytes.size() < headerSize + sizeof(uint64_t) || std::memcmp(bytes.data(), kSaveMagic, kSaveMagicSize) != 0) {
        error = "this is not a Rim3D save file";
        return false;
    }
    uint32_t version = 0;
    for (size_t k = 0; k < 4; ++k) {
        version |= static_cast<uint32_t>(bytes[kSaveMagicSize + k]) << (8 * k);
    }
    if (version == 0 || version > kSaveFormatVersion) {
        error = "this save is format " + std::to_string(version) + ", made by a newer version of the game (this one reads up to " +
                std::to_string(kSaveFormatVersion) + ")";
        return false;
    }
    if (version < kSaveOldestFormat) {
        error = "this save is format " + std::to_string(version) + ", made before the job system; this version reads format " +
                std::to_string(kSaveOldestFormat) + " and later";
        return false;
    }
    const size_t bodyEnd = bytes.size() - sizeof(uint64_t);
    uint64_t stored = 0;
    for (size_t k = 0; k < 8; ++k) {
        stored |= static_cast<uint64_t>(bytes[bodyEnd + k]) << (8 * k);
    }
    if (saveChecksum(bytes.data(), bodyEnd) != stored) {
        error = "the save file is damaged (its checksum doesn't match)";
        return false;
    }
    SaveBinaryReader reader(bytes.data() + headerSize, bodyEnd - headerSize, version);
    reader.setRemap(remap);
    out = SaveData();
    if (version >= kSaveSectionsFormat) {
        reader.readSections();
        saveSections(reader, out);
        const std::string* unknown = reader.failed() ? nullptr : reader.unknownSection();
        if (unknown != nullptr) {
            error = "this save has a '" + *unknown + "' section this version of the game doesn't know, so it was made by a newer version";
            return false;
        }
    } else {
        saveLegacyData(reader, out);
    }
    if (reader.failed()) {
        error = reader.error();
        return false;
    }
    if (!reader.atEnd()) {
        error = "the save file has extra data after the end";
        return false;
    }
    return true;
}

std::string saveJsonText(SaveData& data) {
    SaveJson root = SaveJson::object();
    root["format"] = kSaveFormatName;
    root["formatVersion"] = kSaveFormatVersion;
    SaveJsonWriter writer(root);
    saveSections(writer, data);
    return root.dump(1) + "\n";
}

}  // namespace

// Reads and restores the sim's private state. A friend of Sim.
class SimSaveAccess {
public:
    static SaveData collect(const Sim& sim);
    static bool restore(Sim& sim, SaveData& data, std::string& error);
    static void collectEntity(const Sim& sim, Entity e, SaveEntity& out);
    static bool restoreEntity(Sim& sim, SaveEntity& e, std::string& error);
    static bool moveThings(Sim& from, const std::vector<Entity>& roots, Sim& to, const std::vector<Entity>& into, bool keepPawns,
                           std::vector<Entity>& made, std::string& error);
    // A sim with the saved settings and a regenerated map, ready for restore.
    static std::unique_ptr<Sim> makeEmpty(const SaveData& data, std::shared_ptr<const DefDatabase> defs,
                                          std::string& error);
};

std::unique_ptr<Sim> SimSaveAccess::makeEmpty(const SaveData& data, std::shared_ptr<const DefDatabase> defs,
                                              std::string& error) {
    SimSettings settings = data.settings;
    settings.wildAnimals = data.wildAnimals;  // saved in the animals section, not the sim section
    settings.insectLair = data.insectLair;
    settings.volcano = data.volcanoHere;
    settings.lairAt = data.lairAt;
    settings.town = data.skyTown;
    settings.world = data.world;              // and the world in its own
    auto sim = std::unique_ptr<Sim>(new Sim(settings, std::move(defs), Sim::EmptyStart{}));
    if (sim->worldHash_ != data.worldHash) {
        error = "the world generator gives a different world for this seed than when the save was made";
        return nullptr;
    }
    if (data.world.enabled && sim->world_->startTile() != data.world.startTile) {
        error = "the save's start tile can't start a colony on this world";
        return nullptr;
    }
    if (sim->groundHash_ != data.groundHash) {
        error = "this game was saved before an update that changed how the land is made, so it can no longer be opened (the save file is untouched)";
        return nullptr;
    }
    return sim;
}

// One thing as a save keeps it (also what moves a thing to another map, W5).
void SimSaveAccess::collectEntity(const Sim& sim, Entity e, SaveEntity& out) {
    const entt::registry& reg = sim.things_->registry();
    out.id = entt::to_integral(e);
    if (const Thing* thing = reg.try_get<Thing>(e)) {
        out.thing = SaveThing{sim.defs_->get(thing->def).defName(), thing->category};
    }
    if (const Position* position = reg.try_get<Position>(e)) {
        out.position = *position;
    }
    if (const Footprint* footprint = reg.try_get<Footprint>(e)) {
        out.footprint = *footprint;
    }
    if (const StackCount* stack = reg.try_get<StackCount>(e)) {
        out.stack = *stack;
    }
    if (const HitPoints* hitPoints = reg.try_get<HitPoints>(e)) {
        out.hitPoints = *hitPoints;
    }
    if (const Mover* mover = reg.try_get<Mover>(e)) {
        out.mover = *mover;
    }
    if (const Worker* worker = reg.try_get<Worker>(e)) {
        SaveWorker w;
        w.job = worker->job;
        w.workType = worker->job.workType.valid() ? sim.defs_->get(worker->job.workType).defName() : std::string();
        for (const BillUsed& used : worker->job.used) {
            w.used.push_back(SaveBillUsed{sim.defs_->get(used.def).defName(), used.count});
        }
        w.job.used.clear();
        w.avoid = worker->avoid;
        out.worker = std::move(w);
    }
    if (const Spoilage* spoilage = reg.try_get<Spoilage>(e)) {
        SaveSpoilage saved;
        saved.rot = spoilage->rot;
        saved.decay = spoilage->decay;
        saved.poisoned = spoilage->poisoned;
        for (const DefId ingredient : spoilage->ingredients) {
            saved.ingredients.push_back(sim.defs_->get(ingredient).defName());
        }
        out.spoilage = std::move(saved);
    }
    if (const CorpseRot* corpse = reg.try_get<CorpseRot>(e)) {
        out.corpse = *corpse;
    }
    if (const GaitState* gait = reg.try_get<GaitState>(e)) {
        out.gait = *gait;
    }
    if (const Joy* joy = reg.try_get<Joy>(e)) {
        SaveJoy saved;
        saved.joy = *joy;
        const Worker* worker = reg.try_get<Worker>(e);
        if (worker != nullptr && worker->job.activity.valid()) {
            saved.activity = sim.defs_->get(worker->job.activity).defName();
        }
        out.joy = std::move(saved);
    }
    if (const WorkSettings* work = reg.try_get<WorkSettings>(e)) {
        SaveWorkSettings w;
        for (const WorkPriority& entry : work->entries) {
            w.entries.push_back(SaveWorkPriority{sim.defs_->get(entry.workType).defName(), entry.priority, entry.disabled});
        }
        out.work = std::move(w);
    }
    if (const Carrying* carrying = reg.try_get<Carrying>(e)) {
        out.carrying = *carrying;
    }
    if (const Needs* needs = reg.try_get<Needs>(e)) {
        out.needs = *needs;
    }
    if (const Door* door = reg.try_get<Door>(e)) {
        out.door = *door;
    }
    if (const PowerPart* part = reg.try_get<PowerPart>(e)) {
        out.power = *part;
        out.power->net = 0;  // worked out again on loading
        out.power->watts = 0.0;
    }
    if (const Mood* mood = reg.try_get<Mood>(e)) {
        out.mood = *mood;
    }
    if (const Schedule* schedule = reg.try_get<Schedule>(e)) {
        out.schedule = *schedule;
    }
    if (const Bed* bed = reg.try_get<Bed>(e)) {
        out.bed = *bed;
        // An owner destroyed this very step is struck off in the next one, and by loading (Sim::stateHash skips them too).
        std::erase_if(out.bed->owners, [&](Entity owner) { return !reg.valid(owner); });
    }
    if (const Colonist* colonist = reg.try_get<Colonist>(e)) {
        out.colonist = *colonist;
    }
    if (const PawnLooks* looks = reg.try_get<PawnLooks>(e)) {
        out.looks = *looks;
    }
    if (const MentalBreaker* breaker = reg.try_get<MentalBreaker>(e)) {
        out.mentalBreaker = *breaker;
    }
    if (const Visitor* visitor = reg.try_get<Visitor>(e)) {
        out.visitor = *visitor;
    }
    if (const Inspired* inspired = reg.try_get<Inspired>(e)) {
        out.inspired = *inspired;
    }
    out.playerControlled = reg.all_of<PlayerControl>(e);
    if (const ConstructionSite* site = reg.try_get<ConstructionSite>(e)) {
        SaveSite s;
        s.stage = site->stage;
        s.stuff = site->stuff.valid() ? sim.defs_->get(site->stuff).defName() : std::string();
        s.origin = site->origin;
        s.rotation = site->rotation;
        s.sizeX = site->sizeX;
        s.sizeY = site->sizeY;
        for (const MaterialCount& m : site->materials) {
            s.materials.push_back(SaveMaterial{sim.defs_->get(m.item).defName(), m.needed, m.have});
        }
        s.workTotal = site->workTotal;
        s.workDone = site->workDone;
        s.floor = site->floor.valid() ? sim.defs_->get(site->floor).defName() : std::string();
        out.site = std::move(s);
    }
    if (const BuiltOf* made = reg.try_get<BuiltOf>(e)) {
        out.builtOf = sim.defs_->get(made->stuff).defName();
    }
    if (reg.all_of<MarkedForDeconstruct>(e)) {
        out.marked = SaveMark{};
    }
    if (reg.all_of<NoRepair>(e)) {
        out.noRepair = SaveMark{};
    }
    if (reg.all_of<Forbidden>(e)) {
        out.forbidden = SaveMark{};
    }
    if (reg.all_of<HaulMarked>(e)) {
        out.haulMarked = SaveMark{};
    }
    if (const Toppled* fallen = reg.try_get<Toppled>(e)) {
        out.toppled = *fallen;
    }
    if (reg.all_of<UprightMarked>(e)) {
        out.uprightMarked = SaveMark{};
    }
    if (reg.all_of<ToppledWasOn>(e)) {
        out.toppledWasOn = SaveMark{};
    }
    if (const BuildingHoles* holes = reg.try_get<BuildingHoles>(e)) {
        out.holes = *holes;
    }
    if (reg.all_of<Unowned>(e)) {
        out.unowned = SaveMark{};
    }
    if (const SiteStock* stock = reg.try_get<SiteStock>(e)) {
        out.siteStock = *stock;
    }
    if (reg.all_of<SitePost>(e)) {
        out.sitePost = SaveMark{};
    }
    if (const Rigged* rig = reg.try_get<Rigged>(e)) {
        out.rigged = *rig;
    }
    if (const ClusterPart* part = reg.try_get<ClusterPart>(e)) {
        out.clusterPart = *part;
    }
    if (const HouseGuest* house = reg.try_get<HouseGuest>(e)) {
        out.houseGuest = *house;
    }
    if (const QuestPrey* prey = reg.try_get<QuestPrey>(e)) {
        out.questPrey = *prey;
    }
    if (const QuestGuest* guest = reg.try_get<QuestGuest>(e)) {
        out.questGuest = *guest;
    }
    if (const StoryPerson* person = reg.try_get<StoryPerson>(e)) {
        out.storyPerson = *person;
    }
    if (const StoryChief* chief = reg.try_get<StoryChief>(e)) {
        out.storyChief = *chief;
    }
    if (reg.all_of<CoreTaken>(e)) {
        out.coreTaken = SaveMark{};
    }
    if (const MagnetHold* hold = reg.try_get<MagnetHold>(e)) {
        out.magnetHold = *hold;
    }
    if (const MagnetFlung* flung = reg.try_get<MagnetFlung>(e)) {
        out.magnetFlung = *flung;
        out.magnetFlung->projectile = kNoEntity;  // projectiles aren't saved: it comes down where it was
    }
    if (reg.all_of<MagnetAdapted>(e)) {
        out.magnetAdapted = SaveMark{};
    }
    if (const InPod* pod = reg.try_get<InPod>(e)) {
        out.inPod = *pod;
    }
    if (const EnergyShield* dome = reg.try_get<EnergyShield>(e)) {
        out.energyShield = *dome;
    }
    if (const BeltCharge* charge = reg.try_get<BeltCharge>(e)) {
        out.beltCharge = *charge;
    }
    if (const WorkRecord* record = reg.try_get<WorkRecord>(e)) {
        out.workRecord = *record;
    }
    if (const Biocode* lock = reg.try_get<Biocode>(e)) {
        out.biocode = Biocode{reg.valid(lock->owner) ? lock->owner : kNoEntity};
    }
    if (const MechMove* move = reg.try_get<MechMove>(e)) {
        out.mechMove = *move;
    }
    if (const MechWreck* wreck = reg.try_get<MechWreck>(e)) {
        out.mechWreck = *wreck;
    }
    if (const MechAbilityWait* wait = reg.try_get<MechAbilityWait>(e)) {
        out.mechAbilities = *wait;
        out.mechAbilities->hackTarget = kNoEntity;  // the beam is only drawn: it isn't saved
        out.mechAbilities->hackBeamLeft = 0;
    }
    if (reg.all_of<PodOpen>(e)) {
        out.podOpen = SaveMark{};
    }
    if (const MovePlan* plan = reg.try_get<MovePlan>(e)) {
        out.movePlan = *plan;
    }
    {
        const MadeOf* made = reg.try_get<MadeOf>(e);
        const Quality* quality = reg.try_get<Quality>(e);
        const PawnOutfit* outfit = reg.try_get<PawnOutfit>(e);
        const Durability* durability = reg.try_get<Durability>(e);
        const Dressing* dressing = reg.try_get<Dressing>(e);
        const Blocking* blocking = reg.try_get<Blocking>(e);
        const ClothMarks* torn = reg.try_get<ClothMarks>(e);
        if (made != nullptr || quality != nullptr || outfit != nullptr || durability != nullptr || reg.all_of<Tainted>(e) ||
            reg.all_of<StripMark>(e) || reg.all_of<HideGear>(e) || dressing != nullptr || blocking != nullptr ||
            torn != nullptr) {
            SaveApparel a;
            a.stuff = made != nullptr && made->stuff.valid() ? sim.defs_->get(made->stuff).defName() : std::string();
            a.quality = quality != nullptr ? static_cast<int>(quality->level) : -1;
            a.tainted = reg.all_of<Tainted>(e);
            a.stripMark = reg.all_of<StripMark>(e);
            a.hasOutfit = outfit != nullptr;
            a.outfit = outfit != nullptr ? outfit->outfit : 0;
            a.nextCheck = outfit != nullptr ? outfit->nextCheck : 0;
            a.hasDurability = durability != nullptr;
            a.durability = durability != nullptr ? durability->share : 1.0f;
            a.hideGear = reg.all_of<HideGear>(e);
            a.hasDressing = dressing != nullptr;
            if (dressing != nullptr) {
                a.dressing = *dressing;
            }
            a.hasBlocking = blocking != nullptr;
            if (blocking != nullptr) {
                a.blocking = *blocking;
            }
            if (torn != nullptr) {
                a.marks = torn->marks;
            }
            out.apparel = std::move(a);
        }
    }
    if (const BillList* list = reg.try_get<BillList>(e)) {
        SaveBillList saved;
        saved.nextId = list->nextId;
        for (const Bill& bill : list->bills) {
            SaveBill b;
            b.id = bill.id;
            b.recipe = sim.defs_->get(bill.recipe).defName();
            b.mode = bill.mode;
            b.count = bill.count;
            b.suspended = bill.suspended;
            b.skillMin = bill.skillMin;
            b.skillMax = bill.skillMax;
            b.radius = bill.radius;
            b.storeZone = bill.storeZone;
            b.countZone = bill.countZone;
            b.unpauseAt = bill.unpauseAt;
            b.satisfied = bill.satisfied;
            b.ordered = bill.ordered;
            for (const DefId def : bill.disallowed) {
                b.disallowed.push_back(sim.defs_->get(def).defName());
            }
            saved.bills.push_back(std::move(b));
        }
        out.bills = std::move(saved);
    }
    if (const PoolPart* dug = reg.try_get<PoolPart>(e)) {
        out.poolPart = *dug;
    }
    if (const Swim* swimmer = reg.try_get<Swim>(e)) {
        out.swim = *swimmer;
    }
    if (const SwimFresh* fresh = reg.try_get<SwimFresh>(e)) {
        out.swimFresh = *fresh;
    }
    if (const OilPart* works = reg.try_get<OilPart>(e)) {
        out.oilPart = *works;
    }
    if (const TrapCatch* trap = reg.try_get<TrapCatch>(e)) {
        SaveTrapCatch saved;
        saved.due = trap->due;
        for (const auto& [item, count] : trap->fish) {
            saved.fish.emplace_back(sim.defs_->get(item).defName(), count);
        }
        out.trapCatch = std::move(saved);
    }
    if (const Fuel* fuel = reg.try_get<Fuel>(e)) {
        out.fuel = *fuel;
    }
    if (const StoreIn* store = reg.try_get<StoreIn>(e)) {
        out.storeIn = *store;
    }
    if (reg.all_of<RepairMark>(e) || reg.all_of<FitOrder>(e) || reg.all_of<FittedParts>(e)) {
        SaveRepair saved;
        saved.marked = reg.all_of<RepairMark>(e);
        if (const FitOrder* order = reg.try_get<FitOrder>(e)) {
            saved.order = sim.defs_->get(order->part).defName();
        }
        if (const FittedParts* parts = reg.try_get<FittedParts>(e)) {
            for (const DefId part : parts->parts) {
                saved.parts.push_back(sim.defs_->get(part).defName());
            }
        }
        out.repair = std::move(saved);
    }
    if (const Health* health = reg.try_get<Health>(e)) {
        SaveHealth saved;
        saved.protagonist = health->protagonist;
        saved.rest = health->rest;
        for (const Injury& injury : health->injuries) {
            saved.injuries.push_back(SaveInjury{injury.part, sim.defs_->get(injury.hediff).defName(), injury.severity,
                                                injury.tendQuality, injury.peak, injury.infectAt});
        }
        for (const Disease& disease : health->diseases) {
            saved.diseases.push_back(SaveDisease{sim.defs_->get(disease.def).defName(), disease.severity, disease.tendQuality,
                                                 disease.tendedUntil, disease.tendTotal, disease.part});
        }
        for (const Immunity& immunity : health->immunities) {
            saved.immunities.push_back(SaveImmunity{sim.defs_->get(immunity.def).defName(), immunity.level});
        }
        saved.missing = health->missing;
        for (const AddedPart& added : health->added) {
            saved.added.push_back(SaveAddedPart{added.part, sim.defs_->get(added.hediff).defName()});
        }
        saved.bloodLoss = health->bloodLoss;
        saved.bleedStoppedAt = health->bleedStoppedAt;
        saved.zoneHurtAt = health->zoneHurtAt;
        saved.zoneOverkill = health->zoneOverkill;
        for (const EnvironmentHediff& env : health->environment) {
            saved.environment.push_back(SaveEnvironmentHediff{sim.defs_->get(env.def).defName(), env.severity});
        }
        saved.dead = health->dead;
        saved.cause = health->cause;
        saved.downed = health->downed;
        saved.dirty = health->dirty;
        out.health = std::move(saved);
    }
    if (const Posture* posture = reg.try_get<Posture>(e)) {
        out.posture = *posture;
    }
    if (const Gear* gear = reg.try_get<Gear>(e)) {
        out.gear = *gear;
    }
    if (const EquippedBy* by = reg.try_get<EquippedBy>(e)) {
        out.equippedBy = *by;
    }
    if (const Shooter* shooter = reg.try_get<Shooter>(e)) {
        out.shooter = *shooter;
    }
    if (const Faction* faction = reg.try_get<Faction>(e)) {
        out.faction = *faction;
    }
    if (const Fighter* fighter = reg.try_get<Fighter>(e)) {
        out.fighter = *fighter;
    }
    if (const Hunter* hunter = reg.try_get<Hunter>(e)) {
        out.hunter = *hunter;
    }
    if (const Pounce* pounce = reg.try_get<Pounce>(e)) {
        out.pounce = *pounce;
    }
    if (const Suicide* suicide = reg.try_get<Suicide>(e)) {
        out.suicide = *suicide;
    }
    if (const Magazine* magazine = reg.try_get<Magazine>(e)) {
        out.magazine = *magazine;
    }
    if (const WeaponAmmo* ammo = reg.try_get<WeaponAmmo>(e)) {
        out.weaponAmmo = *ammo;
    }
    if (const DefensePlan* plan = reg.try_get<DefensePlan>(e)) {
        out.defense = *plan;
    }
    if (const Raider* raider = reg.try_get<Raider>(e)) {
        out.raider = *raider;
    }
    if (const Kidnapped* kidnapped = reg.try_get<Kidnapped>(e)) {
        out.kidnapped = *kidnapped;
    }
    if (const Facility* facility = reg.try_get<Facility>(e)) {
        out.facility = *facility;
    }
    if (const InsideFacility* inside = reg.try_get<InsideFacility>(e)) {
        out.insideFacility = *inside;
    }
    if (const Grave* grave = reg.try_get<Grave>(e)) {
        out.grave = *grave;
    }
    if (const BodyMark* mark = reg.try_get<BodyMark>(e)) {
        out.bodyMark = *mark;
    }
    if (const DeathRecord* death = reg.try_get<DeathRecord>(e)) {
        out.deathRecord = *death;
    }
    if (const LyingDead* lying = reg.try_get<LyingDead>(e)) {
        out.lyingDead = *lying;
    }
    if (reg.all_of<Binder>(e)) {
        out.binder = Binder{};
    }
    if (const MachineMind* mind = reg.try_get<MachineMind>(e)) {
        out.machineMind = *mind;
    }
    if (const ColonyMech* machine = reg.try_get<ColonyMech>(e)) {
        out.colonyMech = *machine;
    }
    if (const ExtraGenes* extra = reg.try_get<ExtraGenes>(e)) {
        out.extraGenes = *extra;
    }
    if (const RecoilKick* kick = reg.try_get<RecoilKick>(e)) {
        out.kick = *kick;
    }
    if (const DodgeRoll* roll = reg.try_get<DodgeRoll>(e)) {
        out.roll = *roll;
    }
    if (const BodyMotion* motion = reg.try_get<BodyMotion>(e)) {
        out.motion = SaveMotion{motion->clip.valid() ? sim.defs_->get(motion->clip).defName() : std::string(), *motion};
    }
    if (const Gear* gear = reg.try_get<Gear>(e); gear != nullptr && !gear->stowed.empty()) {
        out.stowed = gear->stowed;
    }
    if (const Gear* gear = reg.try_get<Gear>(e); gear != nullptr && !gear->inventory.empty()) {
        out.inventory = gear->inventory;
    }
    if (const Gear* gear = reg.try_get<Gear>(e); gear != nullptr && gear->offhand != kNoEntity) {
        out.offhand = gear->offhand;
    }
    if (const WeaponSwitch* change = reg.try_get<WeaponSwitch>(e)) {
        out.weaponSwitch = *change;
    }
    if (const HandsFree* hands = reg.try_get<HandsFree>(e)) {
        out.handsFree = *hands;
    }
    if (const GettingClear* clear = reg.try_get<GettingClear>(e)) {
        out.gettingClear = *clear;
    }
    if (const Animal* animal = reg.try_get<Animal>(e)) {
        out.animal = *animal;
    }
    if (const Prisoner* prisoner = reg.try_get<Prisoner>(e)) {
        out.prisoner = *prisoner;
    }
    if (const PrisonBed* prisonBed = reg.try_get<PrisonBed>(e)) {
        out.prisonBed = *prisonBed;
    }
    if (const ArrestOrder* arrest = reg.try_get<ArrestOrder>(e)) {
        out.arrest = *arrest;
    }
    if (const Slave* slave = reg.try_get<Slave>(e)) {
        out.slave = *slave;
    }
    if (const Operations* operations = reg.try_get<Operations>(e)) {
        SaveOperations saved;
        saved.nextId = operations->nextId;
        for (const Operation& op : operations->list) {
            saved.list.push_back(SaveOperation{op.id, sim.defs_->get(op.recipe).defName(), op.part});
        }
        out.operations = std::move(saved);
    }
    if (const MedicalSettings* medical = reg.try_get<MedicalSettings>(e)) {
        out.medical = *medical;
    }
    if (const AnimalCare* care = reg.try_get<AnimalCare>(e)) {
        out.care = *care;
    }
    if (const InsectTrack* track = reg.try_get<InsectTrack>(e)) {
        out.track = *track;
    }
    if (const AnimalBreed* breed = reg.try_get<AnimalBreed>(e)) {
        out.breed = *breed;
    }
    if (const Hatching* hatching = reg.try_get<Hatching>(e)) {
        out.hatching = *hatching;
    }
    if (const Young* young = reg.try_get<Young>(e)) {
        out.young = *young;
    }
    if (const Burning* burning = reg.try_get<Burning>(e)) {
        out.burning = *burning;
    }
    if (const Turret* turret = reg.try_get<Turret>(e)) {
        out.turret = *turret;
    }
    if (const Artillery* artillery = reg.try_get<Artillery>(e)) {
        out.artillery = *artillery;
    }
    if (const ArtilleryShell* shell = reg.try_get<ArtilleryShell>(e)) {
        out.shell = SaveShell{sim.defs_->get(shell->def).defName(), sim.defs_->get(shell->gun).defName(), *shell};
    }
    if (const Trap* trap = reg.try_get<Trap>(e)) {
        out.trap = *trap;
    }
    if (const Window* window = reg.try_get<Window>(e)) {
        out.window = *window;
    }
    if (const ForcedWork* forced = reg.try_get<ForcedWork>(e)) {
        out.forcedWork = SaveForcedWork{forced->anchor, sim.defs_->get(forced->workType).defName(),
                                        forced->prefer.valid() ? sim.defs_->get(forced->prefer).defName() : std::string(),
                                        forced->growingZone};
    }
    if (const Attunement* a = reg.try_get<Attunement>(e)) {
        SaveAttunement saved{a->level, a->strain, a->focus, {}};
        for (const DefId p : a->powers) {
            saved.powers.push_back(sim.defs_->get(p).defName());
        }
        out.attunement = std::move(saved);
    }
    if (const Casting* c = reg.try_get<Casting>(e)) {
        out.casting = SaveCasting{sim.defs_->get(c->power).defName(), *c};
    }
    if (const Stunned* s = reg.try_get<Stunned>(e)) {
        out.stunned = *s;
    }
    if (const Patching* p = reg.try_get<Patching>(e)) {
        out.patching = *p;
    }
    if (const ResonanceEffects* fx = reg.try_get<ResonanceEffects>(e)) {
        out.resonanceFx = *fx;
    }
    if (const Melee* melee = reg.try_get<Melee>(e)) {
        out.melee = *melee;
    }
    if (const Stamina* stamina = reg.try_get<Stamina>(e)) {
        out.stamina = *stamina;
    }
    if (const Traverse* traverse = reg.try_get<Traverse>(e)) {
        out.traverse = *traverse;
    }
    if (const JumpPackFuel* fuel = reg.try_get<JumpPackFuel>(e)) {
        out.jumpPackFuel = *fuel;
    }
    if (const Rider* rider = reg.try_get<Rider>(e)) {
        out.rider = *rider;
    }
    if (const Mount* mount = reg.try_get<Mount>(e)) {
        out.mount = *mount;
    }
    if (const MountUp* mountUp = reg.try_get<MountUp>(e)) {
        out.mountUp = *mountUp;
    }
    if (const OwnRide* ownRide = reg.try_get<OwnRide>(e)) {
        out.ownRide = *ownRide;
    }
    if (const GotOff* gotOff = reg.try_get<GotOff>(e)) {
        out.gotOff = *gotOff;
    }
    if (const Thrown* thrown = reg.try_get<Thrown>(e)) {
        out.thrown = *thrown;
    }
    if (const EggClock* eggClock = reg.try_get<EggClock>(e)) {
        out.eggClock = *eggClock;
    }
    if (const Held* held = reg.try_get<Held>(e)) {
        out.held = *held;
    }
    if (const Grab* grab = reg.try_get<Grab>(e)) {
        out.grab = *grab;
    }
    if (const RiftClimber* climber = reg.try_get<RiftClimber>(e)) {
        out.climber = *climber;
    }
    if (const Lurker* lurker = reg.try_get<Lurker>(e)) {
        out.lurker = *lurker;
    }
    if (const WallRunner* wallRunner = reg.try_get<WallRunner>(e)) {
        out.wallRunner = *wallRunner;
    }
    if (const Gazer* gazer = reg.try_get<Gazer>(e)) {
        out.gazer = *gazer;
    }
    if (const Flight* flight = reg.try_get<Flight>(e)) {
        out.flight = *flight;
    }
    if (const Gliding* gliding = reg.try_get<Gliding>(e)) {
        out.gliding = *gliding;
    }
    if (const Levitating* levitating = reg.try_get<Levitating>(e)) {
        out.levitating = *levitating;
    }
    if (const Terrified* terrified = reg.try_get<Terrified>(e)) {
        out.terrified = *terrified;
    }
    if (const CraftFare* fare = reg.try_get<CraftFare>(e)) {
        out.fare = *fare;
    }
    if (const Stranded* stranded = reg.try_get<Stranded>(e)) {
        out.stranded = *stranded;
    }

    if (const Wings* wings = reg.try_get<Wings>(e)) {
        out.wings = *wings;
    }
    if (const RunDown* runDown = reg.try_get<RunDown>(e)) {
        out.runDown = *runDown;
    }
    if (const Checked* checked = reg.try_get<Checked>(e)) {
        out.checked = *checked;
    }
    if (reg.all_of<Saddled>(e)) {
        out.saddled = Saddled{};
    }
    if (const OwnMount* ownMount = reg.try_get<OwnMount>(e)) {
        out.ownMount = *ownMount;
    }
    if (const Perch* perch = reg.try_get<Perch>(e)) {
        out.perch = *perch;
    }
    if (const Hang* hang = reg.try_get<Hang>(e)) {
        out.hang = *hang;
    }
    if (const RunMemory* runMemory = reg.try_get<RunMemory>(e)) {
        out.runMemory = *runMemory;
    }
    if (const Hop* hop = reg.try_get<Hop>(e)) {
        out.hop = *hop;
    }
    if (const InCover* inCover = reg.try_get<InCover>(e)) {
        out.inCover = *inCover;
    }
    if (const PartyMember* party = reg.try_get<PartyMember>(e)) {
        out.party = *party;
    }
    if (const GearChoice* gearChoice = reg.try_get<GearChoice>(e)) {
        out.gearChoice = *gearChoice;
    }
    if (const ApparelOwner* apparelOwner = reg.try_get<ApparelOwner>(e)) {
        out.apparelOwner = *apparelOwner;
    }
    if (const HandCarry* handCarry = reg.try_get<HandCarry>(e)) {
        out.handCarry = *handCarry;
    }
    if (const HandCarried* handCarried = reg.try_get<HandCarried>(e)) {
        out.handCarried = *handCarried;
    }
    if (const Executioner* executioner = reg.try_get<Executioner>(e)) {
        out.executioner = *executioner;
    }
    if (const ExecutionVictim* executionVictim = reg.try_get<ExecutionVictim>(e)) {
        out.executionVictim = *executionVictim;
    }
    if (const Grudges* grudges = reg.try_get<Grudges>(e)) {
        out.grudges = *grudges;
    }
    if (const BodyLies* bodyLies = reg.try_get<BodyLies>(e)) {
        out.bodyLies = *bodyLies;
    }
    if (const PoiseMeter* meter = reg.try_get<PoiseMeter>(e)) {
        out.poiseMeter = *meter;
    }
    if (const Social* social = reg.try_get<Social>(e)) {
        out.social = *social;
    }
    if (const SocialFight* fight = reg.try_get<SocialFight>(e)) {
        out.socialFight = *fight;
    }
    if (const Lovin* lovin = reg.try_get<Lovin>(e)) {
        out.lovin = *lovin;
    }
    if (reg.all_of<ForcedWear>(e)) {
        out.forcedWear = true;
    }
    if (const KissDate* kiss = reg.try_get<KissDate>(e)) {
        out.kissDate = *kiss;
    }
    if (const ConcubineAsk* ask = reg.try_get<ConcubineAsk>(e)) {
        out.concubineAsk = *ask;
    }
    if (const Projectile* p = reg.try_get<Projectile>(e)) {
        out.projectile = SaveProjectile{sim.defs_->get(p->def).defName(), sim.defs_->get(p->weapon).defName(), *p};
    }
    if (const Grenade* g = reg.try_get<Grenade>(e)) {
        out.grenade = SaveGrenade{sim.defs_->get(g->def).defName(), g->item.valid() ? sim.defs_->get(g->item).defName() : std::string(), *g};
    }
    if (const Belt* belt = reg.try_get<Belt>(e)) {
        SaveBelt saved;
        for (const BeltStack& s : belt->stacks) {
            saved.stacks.push_back(SaveBeltStack{sim.defs_->get(s.item).defName(), s.count});
        }
        out.belt = std::move(saved);
    }
    if (const Thrower* t = reg.try_get<Thrower>(e)) {
        out.thrower = SaveThrower{t->item.valid() ? sim.defs_->get(t->item).defName() : std::string(), *t};
    }
    if (const KnockedDown* k = reg.try_get<KnockedDown>(e)) {
        out.knocked = *k;
    }
    if (const Staggered* st = reg.try_get<Staggered>(e)) {
        out.staggered = *st;
    }
    if (const BlastPunted* punted = reg.try_get<BlastPunted>(e)) {
        out.punted = *punted;
    }
    if (const Poise* poise = reg.try_get<Poise>(e)) {
        out.poise = *poise;
    }
    if (const Talking* talk = reg.try_get<Talking>(e)) {
        out.talking = SaveTalking{talk->def.valid() ? sim.defs_->get(talk->def).defName() : std::string(), *talk};
    }
    if (const AwayPawn* away = reg.try_get<AwayPawn>(e)) {
        out.away = *away;
    }
    if (const ConcubineRole* role = reg.try_get<ConcubineRole>(e)) {
        out.concubineRole = *role;
    }
    if (const RoleAnswer* answer = reg.try_get<RoleAnswer>(e)) {
        out.roleAnswer = *answer;
    }
    if (const Attended* attended = reg.try_get<Attended>(e)) {
        out.attended = *attended;
    }
    if (const Outing* outing = reg.try_get<Outing>(e)) {
        out.outing = *outing;
    }
}

// Puts one saved thing's parts back on the entity with its id, which has none yet.
bool SimSaveAccess::restoreEntity(Sim& sim, SaveEntity& e, std::string& error) {
    Things& things = *sim.things_;
    entt::registry& reg = things.registry();
    (void)things;
    const Entity entity = static_cast<Entity>(e.id);
    if (e.thing) {
        const Def* def = sim.defs_->find(kSaveThingsKind, e.thing->def);
        if (def == nullptr) {
            error = "the save has a thing made from '" + e.thing->def + "', which the data files no longer have";
            return false;
        }
        reg.emplace<Thing>(entity, Thing{def->id(), e.thing->category});
    }
    if (e.position) {
        // A pawn may stand out past the edge, within reach (docs/design/outland.md); nothing else is ever off the map.
        const bool outThere = e.thing && e.thing->category == ThingCategory::Pawn && e.position->level == 0 &&
                              sim.map_.inOuterReach(e.position->x, e.position->y);
        if (!sim.map_.inBounds(cellOf(*e.position)) && !outThere) {
            error = "the save has a thing outside the map";
            return false;
        }
        reg.emplace<Position>(entity, *e.position);
    }
    if (e.footprint) {
        reg.emplace<Footprint>(entity, *e.footprint);
    }
    if (e.stack) {
        reg.emplace<StackCount>(entity, *e.stack);
    }
    if (e.hitPoints) {
        reg.emplace<HitPoints>(entity, *e.hitPoints);
    }
    if (e.mover) {
        reg.emplace<Mover>(entity, std::move(*e.mover));
    }
    if (e.worker) {
        Worker worker;
        worker.job = e.worker->job;
        worker.job.workType = DefId{};
        worker.job.activity = DefId{};  // from the recreation section below
        if (!e.worker->workType.empty()) {
            // A work type the data files dropped leaves the job without one; it runs on.
            worker.job.workType = sim.defs_->idOf(kSaveWorkTypesKind, e.worker->workType);
        }
        for (const SaveBillUsed& used : e.worker->used) {
            const DefId def = sim.defs_->idOf(kSaveThingsKind, used.def);
            if (!def.valid()) {
                error = "the save has a bill job with '" + used.def + "', which the data files no longer have";
                return false;
            }
            worker.job.used.push_back(BillUsed{def, used.count});
        }
        worker.avoid = std::move(e.worker->avoid);
        reg.emplace<Worker>(entity, std::move(worker));
    }
    if (e.work) {
        // Matched to today's work types by name: one the save doesn't know gets the default
        // priority, one the data files dropped is forgotten.
        WorkSettings work = sim.jobs_->defaultWorkSettings();
        for (WorkPriority& entry : work.entries) {
            for (const SaveWorkPriority& saved : e.work->entries) {
                if (saved.workType == sim.defs_->get(entry.workType).defName()) {
                    entry.priority = saved.priority;
                    entry.disabled = saved.disabled;
                }
            }
        }
        reg.emplace<WorkSettings>(entity, std::move(work));
    }
    if (e.carrying) {
        reg.emplace<Carrying>(entity, *e.carrying);
    }
    if (e.needs) {
        reg.emplace<Needs>(entity, *e.needs);
    }
    if (e.mood) {
        reg.emplace<Mood>(entity, *e.mood);
    }
    if (e.footprint && e.footprint->isDoor) {
        reg.emplace<Door>(entity, e.door.value_or(Door{}));  // saves before format 12: closed
    }
    if (e.power) {
        reg.emplace<PowerPart>(entity, *e.power);
    } else if (e.footprint && e.thing && sim.defs_->get(reg.get<Thing>(entity).def).has("power")) {
        reg.emplace<PowerPart>(entity);  // saves from before the section: switched on, unpowered until the first step
    }
    if (e.schedule) {
        reg.emplace<Schedule>(entity, *e.schedule);
    }
    if (e.bed) {
        reg.emplace<Bed>(entity, *e.bed);
    }
    if (e.colonist) {
        reg.emplace<Colonist>(entity, std::move(*e.colonist));
    }
    if (e.site) {
        ConstructionSite site;
        site.stage = e.site->stage;
        if (!e.site->stuff.empty()) {
            site.stuff = sim.defs_->idOf(kSaveThingsKind, e.site->stuff);
            if (!site.stuff.valid()) {
                error = "the save has a building plan made of '" + e.site->stuff + "', which the data files no longer have";
                return false;
            }
        }
        site.origin = e.site->origin;
        site.rotation = e.site->rotation;
        site.sizeX = e.site->sizeX;
        site.sizeY = e.site->sizeY;
        for (const SaveMaterial& m : e.site->materials) {
            const DefId item = sim.defs_->idOf(kSaveThingsKind, m.item);
            if (!item.valid()) {
                error = "the save has a building plan that needs '" + m.item + "', which the data files no longer have";
                return false;
            }
            site.materials.push_back(MaterialCount{item, m.needed, m.have});
        }
        site.workTotal = e.site->workTotal;
        site.workDone = e.site->workDone;
        if (!e.site->floor.empty()) {
            site.floor = sim.defs_->idOf("Terrain", e.site->floor);
            if (!site.floor.valid()) {
                error = "the save has a floor plan for '" + e.site->floor + "', which the data files no longer have";
                return false;
            }
        }
        if (!e.thing || !e.position || e.thing->category != ThingCategory::Building) {
            error = "the save has a building plan that isn't a building on the map";
            return false;
        }
        reg.emplace<ConstructionSite>(entity, std::move(site));
    }
    if (e.builtOf) {
        const DefId stuff = sim.defs_->idOf(kSaveThingsKind, *e.builtOf);
        if (!stuff.valid()) {
            error = "the save has a building made of '" + *e.builtOf + "', which the data files no longer have";
            return false;
        }
        reg.emplace<BuiltOf>(entity, BuiltOf{stuff});
    }
    if (e.marked) {
        reg.emplace<MarkedForDeconstruct>(entity);
    }
    if (e.noRepair) {
        reg.emplace<NoRepair>(entity);
    }
    if (e.forbidden) {
        reg.emplace<Forbidden>(entity);
    }
    if (e.haulMarked) {
        reg.emplace<HaulMarked>(entity);
    }
    if (e.toppled) {
        reg.emplace<Toppled>(entity, *e.toppled);
    }
    if (e.uprightMarked) {
        reg.emplace<UprightMarked>(entity);
    }
    if (e.toppledWasOn) {
        reg.emplace<ToppledWasOn>(entity);
    }
    if (e.holes) {
        reg.emplace<BuildingHoles>(entity, *e.holes);
    }
    if (e.unowned) {
        reg.emplace<Unowned>(entity);
    }
    if (e.siteStock) {
        reg.emplace<SiteStock>(entity, *e.siteStock);
    }
    if (e.sitePost) {
        reg.emplace<SitePost>(entity);
    }
    if (e.rigged) {
        reg.emplace<Rigged>(entity, *e.rigged);
    }
    if (e.clusterPart) {
        reg.emplace<ClusterPart>(entity, *e.clusterPart);
    }
    if (e.houseGuest) {
        reg.emplace<HouseGuest>(entity, *e.houseGuest);
    }
    if (e.questPrey) {
        reg.emplace<QuestPrey>(entity, *e.questPrey);
    }
    if (e.questGuest) {
        reg.emplace<QuestGuest>(entity, *e.questGuest);
    }
    if (e.storyPerson) {
        reg.emplace<StoryPerson>(entity, *e.storyPerson);
    }
    if (e.storyChief) {
        reg.emplace<StoryChief>(entity, *e.storyChief);
    }
    if (e.coreTaken) {
        reg.emplace<CoreTaken>(entity);
    }
    if (e.magnetHold) {
        reg.emplace<MagnetHold>(entity, *e.magnetHold);
    }
    if (e.magnetFlung) {
        reg.emplace<MagnetFlung>(entity, *e.magnetFlung);
    }
    if (e.magnetAdapted) {
        reg.emplace<MagnetAdapted>(entity);
    }
    if (e.inPod) {
        reg.emplace<InPod>(entity, *e.inPod);
    }
    if (e.podOpen) {
        reg.emplace<PodOpen>(entity);
    }
    if (e.energyShield) {
        reg.emplace<EnergyShield>(entity, *e.energyShield);
    }
    if (e.beltCharge) {
        reg.emplace<BeltCharge>(entity, *e.beltCharge);
    }
    if (e.workRecord) {
        reg.emplace<WorkRecord>(entity, std::move(*e.workRecord));
    }
    if (e.biocode) {
        reg.emplace<Biocode>(entity, *e.biocode);
    }
    if (e.mechMove) {
        reg.emplace<MechMove>(entity, *e.mechMove);
    }
    if (e.mechWreck) {
        reg.emplace<MechWreck>(entity, *e.mechWreck);
    }
    if (e.mechAbilities) {
        reg.emplace<MechAbilityWait>(entity, *e.mechAbilities);
    }
    if (e.movePlan) {
        reg.emplace<MovePlan>(entity, *e.movePlan);
    }
    if (e.apparel) {
        const SaveApparel& a = *e.apparel;
        if (!a.stuff.empty()) {
            const DefId stuff = sim.defs_->idOf(kSaveThingsKind, a.stuff);
            if (!stuff.valid()) {
                error = "the save has apparel made of '" + a.stuff + "', which the data files no longer have";
                return false;
            }
            reg.emplace<MadeOf>(entity, MadeOf{stuff});
        }
        if (a.quality >= 0) {
            reg.emplace<Quality>(entity, Quality{static_cast<uint8_t>(a.quality)});
        }
        if (a.tainted) {
            reg.emplace<Tainted>(entity);
        }
        if (a.stripMark) {
            reg.emplace<StripMark>(entity);
        }
        if (a.hasOutfit) {
            reg.emplace<PawnOutfit>(entity, PawnOutfit{a.outfit, a.nextCheck});
        }
        if (a.hasDurability) {
            reg.emplace<Durability>(entity, Durability{a.durability});
        }
        if (a.hideGear) {
            reg.emplace<HideGear>(entity);
        }
        if (a.hasDressing) {
            reg.emplace<Dressing>(entity, a.dressing);
        }
        if (a.hasBlocking) {
            reg.emplace<Blocking>(entity, a.blocking);
        }
        if (!a.marks.empty()) {
            reg.emplace<ClothMarks>(entity, ClothMarks{a.marks});
        }
    }
    if (e.looks) {
        reg.emplace<PawnLooks>(entity, std::move(*e.looks));
        if (e.extraGenes) {
            reg.emplace<ExtraGenes>(entity, *e.extraGenes);  // before its genes are made
        }
        sim.giveGenes(entity);  // genes follow the lineage and are not saved (docs/design/genes.md)
    }
    if (e.mentalBreaker) {
        reg.emplace<MentalBreaker>(entity, std::move(*e.mentalBreaker));
    }
    if (e.visitor) {
        reg.emplace<Visitor>(entity, *e.visitor);
    }
    if (e.inspired) {
        reg.emplace<Inspired>(entity, std::move(*e.inspired));
    }
    if (e.bills) {
        BillList list;
        list.nextId = e.bills->nextId;
        for (const SaveBill& saved : e.bills->bills) {
            const Def* recipe = sim.defs_->find("Recipes", saved.recipe);
            if (recipe == nullptr) {
                error = "the save has a bill for '" + saved.recipe + "', which the data files no longer have";
                return false;
            }
            Bill bill;
            bill.id = saved.id;
            bill.recipe = recipe->id();
            bill.mode = saved.mode;
            bill.count = saved.count;
            bill.suspended = saved.suspended;
            bill.skillMin = saved.skillMin;
            bill.skillMax = saved.skillMax;
            bill.radius = saved.radius;
            bill.storeZone = saved.storeZone;
            bill.countZone = saved.countZone;
            bill.unpauseAt = saved.unpauseAt;
            bill.satisfied = saved.satisfied;
            bill.ordered = saved.mode == BillMode::Count ? std::max(saved.ordered, saved.count) : 0;
            for (const std::string& name : saved.disallowed) {
                const Def* item = sim.defs_->find("Things", name);
                if (item == nullptr) {
                    error = "the save has a bill that refuses '" + name + "', which the data files no longer have";
                    return false;
                }
                bill.disallowed.push_back(item->id());
            }
            std::sort(bill.disallowed.begin(), bill.disallowed.end(), [](DefId a, DefId b) { return a.value < b.value; });
            list.bills.push_back(std::move(bill));
        }
        reg.emplace<BillList>(entity, std::move(list));
    }
    if (e.storeIn) {
        reg.emplace<StoreIn>(entity, *e.storeIn);
    }
    if (e.repair) {
        if (e.repair->marked) {
            reg.emplace<RepairMark>(entity);
        }
        if (!e.repair->order.empty()) {
            const DefId part = sim.defs_->idOf("Things", e.repair->order);
            if (!part.valid()) {
                error = "the save has an upgrade order for a part that no longer exists: " + e.repair->order;
                return false;
            }
            reg.emplace<FitOrder>(entity, FitOrder{part});
        }
        if (!e.repair->parts.empty()) {
            FittedParts fitted;
            for (const std::string& name : e.repair->parts) {
                const DefId part = sim.defs_->idOf("Things", name);
                if (!part.valid()) {
                    error = "the save has a gun with a part that no longer exists: " + name;
                    return false;
                }
                fitted.parts.push_back(part);
            }
            reg.emplace<FittedParts>(entity, std::move(fitted));
        }
    }
    if (e.poolPart) {
        reg.emplace_or_replace<PoolPart>(entity, *e.poolPart);
    }
    if (e.swim) {
        reg.emplace<Swim>(entity, *e.swim);
    }
    if (e.swimFresh) {
        reg.emplace<SwimFresh>(entity, *e.swimFresh);
    }
    if (e.oilPart) {
        reg.emplace<OilPart>(entity, *e.oilPart);
    }
    if (e.trapCatch) {
        TrapCatch trap;
        trap.due = e.trapCatch->due;
        for (const auto& [name, count] : e.trapCatch->fish) {
            if (const DefId item = sim.defs_->idOf("Things", name); item.valid()) {
                trap.fish.emplace_back(item, count);
            }
        }
        reg.emplace<TrapCatch>(entity, std::move(trap));
    }
    if (e.fuel) {
        reg.emplace<Fuel>(entity, *e.fuel);
    } else if (e.thing && e.thing->category == ThingCategory::Building && !e.site) {
        // A building saved before fuel existed: it burns fuel now, and starts full (a stove that
        // cooked for free keeps cooking until it first runs low).
        const FuelSpec fuelSpec = readFuelSpec(*sim.defs_, *sim.defs_->find(kSaveThingsKind, e.thing->def));
        if (fuelSpec.present) {
            reg.emplace<Fuel>(entity, Fuel{fuelSpec.capacity});
        }
    }
    if (e.health) {
        Health health;
        health.protagonist = e.health->protagonist;
        health.rest = e.health->rest;
        for (const SaveInjury& injury : e.health->injuries) {
            const Def* hediff = sim.defs_->find("Hediffs", injury.hediff);
            if (hediff == nullptr) {
                error = "the save has an injury of '" + injury.hediff + "', which the data files no longer have";
                return false;
            }
            health.injuries.push_back(Injury{injury.part, hediff->id(), injury.severity, injury.tendQuality, injury.peak, injury.infectAt});
        }
        for (const SaveDisease& disease : e.health->diseases) {
            const Def* hediff = sim.defs_->find("Hediffs", disease.hediff);
            if (hediff == nullptr || !sim.health_->isDisease(hediff->id())) {
                error = "the save has the disease '" + disease.hediff + "', which the data files no longer have";
                return false;
            }
            health.diseases.push_back(Disease{hediff->id(), disease.severity, disease.tendQuality, disease.tendedUntil, disease.tendTotal, disease.part});
        }
        for (const SaveImmunity& immunity : e.health->immunities) {
            const Def* hediff = sim.defs_->find("Hediffs", immunity.hediff);
            if (hediff == nullptr || !sim.health_->isDisease(hediff->id())) {
                error = "the save has an immunity to '" + immunity.hediff + "', which the data files no longer have";
                return false;
            }
            health.immunities.push_back(Immunity{hediff->id(), immunity.level});
        }
        std::sort(health.diseases.begin(), health.diseases.end(), [](const Disease& a, const Disease& b) {
            return a.def.value != b.def.value ? a.def.value < b.def.value : a.part < b.part;
        });
        std::sort(health.immunities.begin(), health.immunities.end(),
                  [](const Immunity& a, const Immunity& b) { return a.def.value < b.def.value; });
        health.missing = e.health->missing;
        for (const SaveAddedPart& added : e.health->added) {
            const Def* hediff = sim.defs_->find("Hediffs", added.hediff);
            std::string partDef;
            DefId item;
            float efficiency = 1.0f;
            if (hediff == nullptr || !sim.health_->addedInfo(hediff->id(), partDef, item, efficiency)) {
                error = "the save has the artificial part '" + added.hediff + "', which the data files no longer have";
                return false;
            }
            health.added.push_back(AddedPart{added.part, hediff->id()});
        }
        health.bloodLoss = e.health->bloodLoss;
        health.bleedStoppedAt = e.health->bleedStoppedAt;
        health.zoneHurtAt = e.health->zoneHurtAt;
        health.zoneOverkill = e.health->zoneOverkill;
        for (const SaveEnvironmentHediff& env : e.health->environment) {
            const Def* hediff = sim.defs_->find("Hediffs", env.hediff);
            if (hediff == nullptr) {
                error = "the save has the illness '" + env.hediff + "', which the data files no longer have";
                return false;
            }
            health.environment.push_back(EnvironmentHediff{hediff->id(), env.severity});
        }
        std::sort(health.environment.begin(), health.environment.end(),
                  [](const EnvironmentHediff& a, const EnvironmentHediff& b) { return a.def.value < b.def.value; });
        health.dead = e.health->dead;
        health.cause = e.health->cause;
        health.downed = e.health->downed;  // with `dirty`: a wound not yet worked out stays pending (refreshAll)
        health.dirty = e.health->dirty;
        const int parts = e.thing ? sim.health_->partCount(reg.get<Thing>(entity).def) : 0;
        for (const Injury& injury : health.injuries) {
            if (injury.part >= parts) {
                error = "the save has an injury on a body part its pawn doesn't have";
                return false;
            }
        }
        for (const MissingPart& missing : health.missing) {
            if (missing.part >= parts) {
                error = "the save has a lost body part its pawn doesn't have";
                return false;
            }
        }
        for (const AddedPart& added : health.added) {
            if (added.part >= parts) {
                error = "the save has an artificial part on a body part its pawn doesn't have";
                return false;
            }
        }
        for (const Disease& disease : health.diseases) {
            if (disease.part >= parts) {
                error = "the save has a disease on a body part its pawn doesn't have";
                return false;
            }
        }
        reg.emplace<Health>(entity, std::move(health));
    } else if (e.thing && e.thing->category == ThingCategory::Pawn &&
               sim.defs_->get(reg.get<Thing>(entity).def).has("race.body")) {
        reg.emplace<Health>(entity);  // saved before pawns had health
    }
    // The lineage's hit points (Orcoid +10%) follow the genes, made above from the looks; not saved.
    if (Health* loadedHealth = reg.try_get<Health>(entity)) {
        if (const PawnGenes* loadedGenes = reg.try_get<PawnGenes>(entity)) {
            loadedHealth->lineageHp = loadedGenes->effects.healthScale;
        }
    }
    if (e.playerControlled) {
        reg.emplace<PlayerControl>(entity);
    }
    if (e.posture) {
        reg.emplace<Posture>(entity, *e.posture);
    } else if (e.thing && e.thing->category == ThingCategory::Pawn) {
        reg.emplace<Posture>(entity);  // saved before pawns had a posture
    }
    if (e.gear) {
        reg.emplace<Gear>(entity, std::move(*e.gear));
    }
    if (e.equippedBy) {
        reg.emplace<EquippedBy>(entity, *e.equippedBy);
    }
    if (e.shooter) {
        reg.emplace<Shooter>(entity, *e.shooter);
    }
    if (e.projectile) {
        Projectile p = e.projectile->p;
        p.def = sim.defs_->idOf("Projectiles", e.projectile->def);
        p.weapon = sim.defs_->idOf(kSaveThingsKind, e.projectile->weapon);
        if (!p.def.valid() || !p.weapon.valid()) {
            error = "the save has a projectile of '" + e.projectile->def + "', which the data files no longer have";
            return false;
        }
        reg.emplace<Projectile>(entity, p);
    }
    if (e.grenade) {
        Grenade g = e.grenade->g;
        g.def = sim.defs_->idOf("Projectiles", e.grenade->def);
        g.item = e.grenade->item.empty() ? DefId{} : sim.defs_->idOf(kSaveThingsKind, e.grenade->item);
        if (!g.def.valid() || (!e.grenade->item.empty() && !g.item.valid())) {
            error = "the save has a grenade of '" + e.grenade->def + "', which the data files no longer have";
            return false;
        }
        reg.emplace<Grenade>(entity, g);
    }
    if (e.belt) {
        Belt belt;
        for (const SaveBeltStack& s : e.belt->stacks) {
            const DefId item = sim.defs_->idOf(kSaveThingsKind, s.item);
            if (!item.valid()) {
                error = "the save has a grenade '" + s.item + "' on a belt, which the data files no longer have";
                return false;
            }
            belt.stacks.push_back(BeltStack{item, s.count});
        }
        reg.emplace<Belt>(entity, std::move(belt));
    }
    if (e.thrower) {
        Thrower t = e.thrower->t;
        t.item = e.thrower->item.empty() ? DefId{} : sim.defs_->idOf(kSaveThingsKind, e.thrower->item);
        if (!e.thrower->item.empty() && !t.item.valid()) {
            error = "the save has a throw of '" + e.thrower->item + "', which the data files no longer have";
            return false;
        }
        reg.emplace<Thrower>(entity, t);
    }
    if (e.knocked) {
        reg.emplace<KnockedDown>(entity, *e.knocked);
    }
    if (e.staggered) {
        reg.emplace<Staggered>(entity, *e.staggered);
    }
    if (e.punted) {
        reg.emplace<BlastPunted>(entity, *e.punted);
    }
    if (e.poise) {
        reg.emplace<Poise>(entity, *e.poise);
    }
    if (e.talking) {
        Talking t = e.talking->t;
        t.def = sim.defs_->idOf("Interactions", e.talking->def);
        if (!t.def.valid()) {
            error = "the save has a talk of '" + e.talking->def + "', which the data files no longer have";
            return false;
        }
        reg.emplace<Talking>(entity, t);
    }
    if (e.faction) {
        reg.emplace<Faction>(entity, *e.faction);
    }
    if (e.fighter) {
        reg.emplace<Fighter>(entity, *e.fighter);
    }
    if (e.hunter) {
        reg.emplace<Hunter>(entity, *e.hunter);
    }
    if (e.pounce) {
        reg.emplace<Pounce>(entity, *e.pounce);
    }
    if (e.suicide) {
        reg.emplace<Suicide>(entity, *e.suicide);
    }
    if (e.magazine) {
        reg.emplace<Magazine>(entity, *e.magazine);
    }
    if (e.weaponAmmo) {
        reg.emplace<WeaponAmmo>(entity, *e.weaponAmmo);
    }
    if (e.kick) {
        reg.emplace<RecoilKick>(entity, *e.kick);
    }
    if (e.roll) {
        reg.emplace<DodgeRoll>(entity, *e.roll);
    }
    if (e.motion) {
        // A clip this game no longer has ends the motion where the body is.
        BodyMotion m = e.motion->m;
        // Only the two deliberate holds have a stopped clock and a way to restart it.
        if (m.rate == 0.0f && !(e.martial && !e.motion->clip.empty()) && (e.motion->clip.empty() || !e.melee ||
            !((e.melee->impaleResumeAt > 0 && e.melee->impaleRate > 0.0f && std::isfinite(e.melee->impaleRate)) ||
              (e.melee->chargeSteps >= 0 && e.melee->chargeRate > 0.0f && std::isfinite(e.melee->chargeRate))))) {
            error = "the save has a stopped motion with no way to resume";
            return false;
        }
        m.clip = e.motion->clip.empty() ? DefId{} : sim.defs_->idOf("MotionClips", e.motion->clip);
        if (m.rate == 0.0f) {
            const bool impale = e.melee && e.melee->impaleResumeAt > 0 && std::isfinite(e.melee->impaleRate) && e.melee->impaleRate > 0.0f;
            const bool charging = e.melee && e.melee->kind == SoulsAttack::Heavy && e.melee->chargeSteps >= 0 &&
                                  std::isfinite(e.melee->chargeRate) && e.melee->chargeRate > 0.0f;
            if (e.motion->clip.empty() || (!impale && !charging && !e.martial)) {
                error = "the save file has a paused body motion without a held attack";
                return false;
            }
        }
        if (e.motion->clip.empty() || m.clip.valid()) {
            reg.emplace<BodyMotion>(entity, m);
        }
    }
    if (e.stowed) {
        if (!reg.all_of<Gear>(entity)) {
            error = "the save has carried weapons on a pawn without gear";
            return false;
        }
        reg.get<Gear>(entity).stowed = *e.stowed;
    }
    if (e.offhand) {
        if (!reg.all_of<Gear>(entity)) {
            error = "the save has an off-hand weapon on a pawn without gear";
            return false;
        }
        reg.get<Gear>(entity).offhand = *e.offhand;
    }
    if (e.inventory) {
        if (!reg.all_of<Gear>(entity)) {
            error = "the save has a bag on a pawn without gear";
            return false;
        }
        reg.get<Gear>(entity).inventory = *e.inventory;
    }
    if (e.weaponSwitch) {
        reg.emplace<WeaponSwitch>(entity, *e.weaponSwitch);
    }
    if (e.handsFree) {
        reg.emplace<HandsFree>(entity, *e.handsFree);
    }
    if (e.gettingClear) {
        reg.emplace<GettingClear>(entity, *e.gettingClear);
    }
    if (e.joy) {
        reg.emplace<Joy>(entity, e.joy->joy);
        if (!e.joy->activity.empty()) {
            // An activity the data files dropped leaves the job without one; it ends at once.
            if (Worker* worker = reg.try_get<Worker>(entity)) {
                worker->job.activity = sim.defs_->idOf("RecreationActivities", e.joy->activity);
            }
        }
    }
    if (e.animal) {
        reg.emplace<Animal>(entity, *e.animal);
        // A young one is as frail as it was, before the loaded health is worked out.
        if (Health* body = reg.try_get<Health>(entity)) {
            body->stageHp = e.animal->bodyShare;
        }
    }
    if (e.operations) {
        Operations operations;
        operations.nextId = e.operations->nextId;
        const int parts = e.thing ? sim.health_->partCount(reg.get<Thing>(entity).def) : 0;
        for (const SaveOperation& saved : e.operations->list) {
            const SurgeryRecipe* recipe = sim.surgery_->recipe(saved.recipe);
            if (recipe == nullptr) {
                error = "the save has an operation '" + saved.recipe + "', which the data files no longer have";
                return false;
            }
            if (saved.part >= parts) {
                error = "the save has an operation on a body part its patient doesn't have";
                return false;
            }
            operations.list.push_back(Operation{saved.id, recipe->def, saved.part});
        }
        reg.emplace<Operations>(entity, std::move(operations));
    }
    if (e.medical) {
        reg.emplace<MedicalSettings>(entity, *e.medical);
    }
    if (e.prisoner) {
        reg.emplace<Prisoner>(entity, *e.prisoner);
    }
    if (e.prisonBed) {
        reg.emplace<PrisonBed>(entity, *e.prisonBed);
    }
    if (e.arrest) {
        reg.emplace<ArrestOrder>(entity, *e.arrest);
    }
    if (e.slave) {
        reg.emplace<Slave>(entity, *e.slave);
    }
    if (e.defense) {
        reg.emplace<DefensePlan>(entity, *e.defense);
    }
    if (e.kidnapped) {
        reg.emplace<Kidnapped>(entity, *e.kidnapped);
    }
    if (e.raider) {
        reg.emplace<Raider>(entity, *e.raider);
    }
    if (e.care) {
        reg.emplace<AnimalCare>(entity, *e.care);
    }
    if (e.track) {
        reg.emplace<InsectTrack>(entity, *e.track);
    }
    if (e.breed) {
        reg.emplace<AnimalBreed>(entity, *e.breed);
    }
    if (e.hatching) {
        reg.emplace<Hatching>(entity, *e.hatching);
    }
    if (e.young) {
        reg.emplace<Young>(entity, *e.young);
    }
    if (e.burning) {
        reg.emplace<Burning>(entity, *e.burning);
    }
    if (e.spoilage) {
        Spoilage spoilage;
        spoilage.rot = e.spoilage->rot;
        spoilage.decay = e.spoilage->decay;
        spoilage.poisoned = e.spoilage->poisoned;
        for (const std::string& name : e.spoilage->ingredients) {
            const DefId ingredient = sim.defs_->idOf(kSaveThingsKind, name);
            if (ingredient.valid()) {  // an ingredient the data files dropped is forgotten
                spoilage.ingredients.push_back(ingredient);
            }
        }
        std::sort(spoilage.ingredients.begin(), spoilage.ingredients.end(),
                  [](DefId a, DefId b) { return a.value < b.value; });
        reg.emplace_or_replace<Spoilage>(entity, std::move(spoilage));
    } else if (e.thing && e.thing->category == ThingCategory::Item && thingHasSpoilage(sim.defs_->get(reg.get<Thing>(entity).def))) {
        reg.emplace<Spoilage>(entity);  // saved before items could spoil
    }
    if (e.gait) {
        reg.emplace_or_replace<GaitState>(entity, *e.gait);
    }
    if (e.corpse) {
        reg.emplace_or_replace<CorpseRot>(entity, *e.corpse);
    }
    if (e.melee) {
        reg.emplace<Melee>(entity, *e.melee);
    }
    if (e.stamina) {
        reg.emplace<Stamina>(entity, *e.stamina);
    }
    if (e.traverse) {
        reg.emplace<Traverse>(entity, *e.traverse);
    }
    if (e.jumpPackFuel) {
        reg.emplace<JumpPackFuel>(entity, *e.jumpPackFuel);
    }
    if (e.facility) {
        reg.emplace<Facility>(entity, *e.facility);
    } else if (e.footprint && e.thing && sim.defs_->get(reg.get<Thing>(entity).def).has("facility")) {
        reg.emplace<Facility>(entity);  // saved before the building did anything
    }
    if (e.insideFacility) {
        reg.emplace<InsideFacility>(entity, *e.insideFacility);
    }
    if (e.grave) {
        reg.emplace<Grave>(entity, *e.grave);
    }
    if (e.bodyMark) {
        reg.emplace<BodyMark>(entity, *e.bodyMark);
    }
    if (e.deathRecord) {
        reg.emplace<DeathRecord>(entity, *e.deathRecord);
    }
    if (e.lyingDead) {
        reg.emplace<LyingDead>(entity, *e.lyingDead);
    }
    if (e.binder) {
        reg.emplace<Binder>(entity);
    }
    if (e.machineMind) {
        reg.emplace<MachineMind>(entity, *e.machineMind);
    }
    if (e.colonyMech) {
        reg.emplace<ColonyMech>(entity, *e.colonyMech);
    }
    if (e.extraGenes) {
        reg.emplace_or_replace<ExtraGenes>(entity, *e.extraGenes);
    }
    if (e.rider) {
        reg.emplace<Rider>(entity, *e.rider);
    }
    if (e.mount) {
        reg.emplace<Mount>(entity, *e.mount);
    }
    if (e.ownRide) {
        reg.emplace<OwnRide>(entity, *e.ownRide);
    }
    if (e.mountUp) {
        reg.emplace<MountUp>(entity, *e.mountUp);
    }
    if (e.gotOff) {
        reg.emplace<GotOff>(entity, *e.gotOff);
    }
    if (e.thrown) {
        reg.emplace<Thrown>(entity, *e.thrown);
    }
    if (e.eggClock) {
        reg.emplace<EggClock>(entity, *e.eggClock);
    }
    if (e.held) {
        reg.emplace<Held>(entity, *e.held);
    }
    if (e.grab) {
        reg.emplace<Grab>(entity, *e.grab);
    }
    if (e.climber) {
        reg.emplace<RiftClimber>(entity, *e.climber);
    }
    if (e.lurker) {
        reg.emplace<Lurker>(entity, *e.lurker);
    }
    if (e.wallRunner) {
        reg.emplace<WallRunner>(entity, *e.wallRunner);
    }
    if (e.gazer) {
        reg.emplace<Gazer>(entity, *e.gazer);
    }
    if (e.flight) {
        reg.emplace<Flight>(entity, *e.flight);
    }
    if (e.gliding) {
        reg.emplace<Gliding>(entity, *e.gliding);
    }
    if (e.levitating) {
        reg.emplace<Levitating>(entity, *e.levitating);
    }
    if (e.terrified) {
        reg.emplace<Terrified>(entity, *e.terrified);
    }
    if (e.fare) {
        reg.emplace<CraftFare>(entity, *e.fare);
    }
    if (e.stranded) {
        reg.emplace<Stranded>(entity, *e.stranded);
    }

    if (e.wings) {
        reg.emplace<Wings>(entity, *e.wings);
    }
    if (e.runDown) {
        reg.emplace<RunDown>(entity, *e.runDown);
    }
    if (e.checked) {
        reg.emplace<Checked>(entity, *e.checked);
    }
    if (e.saddled) {
        reg.emplace<Saddled>(entity);
    }
    if (e.ownMount) {
        reg.emplace<OwnMount>(entity, *e.ownMount);
    }
    if (e.perch) {
        reg.emplace<Perch>(entity, *e.perch);
    }
    if (e.hang) {
        reg.emplace<Hang>(entity, *e.hang);
    }
    if (e.runMemory) {
        reg.emplace<RunMemory>(entity, *e.runMemory);
    }
    if (e.hop) {
        reg.emplace<Hop>(entity, *e.hop);
    }
    if (e.inCover) {
        reg.emplace<InCover>(entity, *e.inCover);
    }
    if (e.party) {
        reg.emplace<PartyMember>(entity, *e.party);
    }
    if (e.gearChoice) {
        reg.emplace<GearChoice>(entity, *e.gearChoice);
    }
    if (e.apparelOwner) {
        reg.emplace<ApparelOwner>(entity, *e.apparelOwner);
    }
    if (e.handCarry) {
        reg.emplace<HandCarry>(entity, *e.handCarry);
    }
    if (e.handCarried) {
        reg.emplace<HandCarried>(entity, *e.handCarried);
    }
    if (e.executioner) {
        reg.emplace<Executioner>(entity, *e.executioner);
    }
    if (e.executionVictim) {
        reg.emplace<ExecutionVictim>(entity, *e.executionVictim);
    }
    if (e.grudges) {
        reg.emplace<Grudges>(entity, *e.grudges);
    }
    if (e.bodyLies) {
        reg.emplace<BodyLies>(entity, *e.bodyLies);
    }
    if (e.poiseMeter) {
        reg.emplace<PoiseMeter>(entity, *e.poiseMeter);
    }
    if (e.social) {
        reg.emplace<Social>(entity, *e.social);
    }
    if (e.socialFight) {
        reg.emplace<SocialFight>(entity, *e.socialFight);
    }
    if (e.lovin) {
        reg.emplace<Lovin>(entity, *e.lovin);
    }
    if (e.forcedWear) {
        reg.emplace<ForcedWear>(entity);
    }
    if (e.kissDate) {
        reg.emplace<KissDate>(entity, *e.kissDate);
    }
    if (e.concubineAsk) {
        reg.emplace<ConcubineAsk>(entity, *e.concubineAsk);
    }
    if (e.turret) {
        reg.emplace<Turret>(entity, *e.turret);
    } else if (e.footprint && e.thing && sim.defs_->get(reg.get<Thing>(entity).def).has("turret")) {
        reg.emplace<Turret>(entity);  // saved before turrets existed
    }
    if (e.artillery) {
        reg.emplace<Artillery>(entity, *e.artillery);
    } else if (e.footprint && e.thing && sim.defs_->get(reg.get<Thing>(entity).def).has("artillery")) {
        reg.emplace<Artillery>(entity);  // saved before artillery existed
    }
    if (e.shell) {
        ArtilleryShell s = e.shell->s;
        s.def = sim.defs_->idOf("Projectiles", e.shell->def);
        s.gun = sim.defs_->idOf(kSaveThingsKind, e.shell->gun);
        if (!s.def.valid() || !s.gun.valid()) {
            error = "the save has a shell of '" + e.shell->def + "', which the data files no longer have";
            return false;
        }
        reg.emplace<ArtilleryShell>(entity, s);
    }
    if (e.window) {
        reg.emplace<Window>(entity, *e.window);
    }
    if (e.forcedWork) {
        // A work type or item the data files dropped ends the order: the pawn goes back to its Work tab.
        ForcedWork forced;
        forced.anchor = e.forcedWork->anchor;
        forced.workType = sim.defs_->idOf(kSaveWorkTypesKind, e.forcedWork->workType);
        forced.prefer = e.forcedWork->prefer.empty() ? DefId{} : sim.defs_->idOf(kSaveThingsKind, e.forcedWork->prefer);
        forced.growingZone = e.forcedWork->growingZone;
        if (forced.workType.valid()) {
            reg.emplace<ForcedWork>(entity, forced);
        }
    }
    if (e.trap) {
        reg.emplace<Trap>(entity, *e.trap);
    } else if (e.footprint && e.thing && sim.defs_->get(reg.get<Thing>(entity).def).has("trap")) {
        reg.emplace<Trap>(entity);
    }
    if (e.attunement) {
        Attunement a;
        a.level = e.attunement->level;
        a.strain = e.attunement->strain;
        a.focus = e.attunement->focus;
        for (const std::string& name : e.attunement->powers) {
            const DefId power = sim.defs_->idOf("Powers", name);
            if (power.valid()) {  // a power the data files dropped is forgotten
                a.powers.push_back(power);
            }
        }
        std::sort(a.powers.begin(), a.powers.end(), [](DefId x, DefId y) { return x.value < y.value; });
        reg.emplace<Attunement>(entity, std::move(a));
    }
    if (e.casting) {
        Casting c = e.casting->c;
        c.power = sim.defs_->idOf("Powers", e.casting->power);
        if (c.power.valid()) {
            reg.emplace<Casting>(entity, c);
        }
    }
    if (e.stunned) {
        reg.emplace<Stunned>(entity, *e.stunned);
    }
    if (e.patching) {
        reg.emplace<Patching>(entity, *e.patching);
    }
    if (e.resonanceFx) {
        reg.emplace<ResonanceEffects>(entity, *e.resonanceFx);
    }
    if (e.away) {
        reg.emplace<AwayPawn>(entity, std::move(*e.away));
    }
    if (e.concubineRole) {
        reg.emplace<ConcubineRole>(entity, *e.concubineRole);
    }
    if (e.roleAnswer) {
        reg.emplace<RoleAnswer>(entity, *e.roleAnswer);
    }
    if (e.attended) {
        reg.emplace<Attended>(entity, *e.attended);
    }
    if (e.outing) {
        reg.emplace<Outing>(entity, *e.outing);
    }
    return true;
}

bool SimSaveAccess::moveThings(Sim& from, const std::vector<Entity>& roots, Sim& to, const std::vector<Entity>& into,
                               bool keepPawns, std::vector<Entity>& made, std::string& error) {
    entt::registry& src = from.things_->registry();
    entt::registry& dst = to.things_->registry();
    made.clear();
    if (into.size() != roots.size() || from.defs_ != to.defs_) {
        error = "the things can't move between these games";
        return false;
    }
    const auto offMapThing = [&](Entity e) { return src.valid(e) && src.all_of<Thing>(e) && !src.all_of<Position>(e); };
    for (size_t i = 0; i < roots.size(); ++i) {
        if (!offMapThing(roots[i]) || src.all_of<AwayPawn>(roots[i])) {
            error = "only things off the map can move to another map";
            return false;
        }
        if (into[i] != kNoEntity && (!dst.valid(into[i]) || dst.all_of<Thing>(into[i]))) {
            error = "the pawn's place on the other map is taken";
            return false;
        }
    }
    // What goes: the roots and every item off the map they name (worn, held, stowed, carried), found by
    // reading their saved parts until nothing new turns up.
    std::vector<Entity> moving(roots.begin(), roots.end());
    std::sort(moving.begin(), moving.end());
    if (std::adjacent_find(moving.begin(), moving.end()) != moving.end()) {
        error = "a thing is named twice";
        return false;
    }
    SaveData packet;
    for (bool grew = true; grew;) {
        grew = false;
        packet.entities.clear();
        for (const Entity e : moving) {
            SaveEntity out;
            collectEntity(from, e, out);
            packet.entities.push_back(std::move(out));
        }
        std::vector<Entity> named;
        const std::function<Entity(Entity)> note = [&](Entity e) {
            named.push_back(e);
            return e;
        };
        SaveData seen;
        if (!saveDecode(saveEncode(packet), seen, error, &note)) {
            return false;
        }
        for (const Entity e : named) {
            if (e != kNoEntity && !std::binary_search(moving.begin(), moving.end(), e) && offMapThing(e) &&
                src.get<Thing>(e).category == ThingCategory::Item) {
                moving.insert(std::lower_bound(moving.begin(), moving.end(), e), e);
                grew = true;
            }
        }
    }
    // Their ids over there: the given empty entities, else new ones.
    std::vector<std::pair<Entity, Entity>> idOf;  // (here, there), in `moving` order
    for (const Entity e : moving) {
        const auto root = std::find(roots.begin(), roots.end(), e);
        const Entity given = root != roots.end() ? into[static_cast<size_t>(root - roots.begin())] : kNoEntity;
        idOf.emplace_back(e, given);
    }
    std::vector<uint8_t> fresh(idOf.size(), 0);
    for (size_t i = 0; i < idOf.size(); ++i) {
        if (idOf[i].second == kNoEntity) {
            idOf[i].second = dst.create();
            fresh[i] = 1;
        }
    }
    const std::function<Entity(Entity)> remap = [&](Entity e) {
        const auto at = std::lower_bound(idOf.begin(), idOf.end(), e, [](const std::pair<Entity, Entity>& p, Entity k) { return p.first < k; });
        return at != idOf.end() && at->first == e ? at->second : kNoEntity;
    };
    SaveData moved;
    if (!saveDecode(saveEncode(packet), moved, error, &remap)) {
        for (size_t i = 0; i < idOf.size(); ++i) {
            if (fresh[i] != 0) {
                dst.destroy(idOf[i].second);
            }
        }
        return false;
    }
    std::vector<AwayPawn> placeholders(idOf.size());
    for (size_t i = 0; i < idOf.size(); ++i) {
        if (AwayPawn* away = dst.try_get<AwayPawn>(idOf[i].second)) {
            placeholders[i] = std::move(*away);
            dst.remove<AwayPawn>(idOf[i].second);
        }
    }
    for (size_t i = 0; i < moved.entities.size(); ++i) {
        SaveEntity& e = moved.entities[i];
        e.id = entt::to_integral(idOf[i].second);
        // Nothing of its old map comes along: no job, path, controller or caravan place.
        e.worker = e.worker ? std::optional<SaveWorker>(SaveWorker{}) : std::nullopt;
        if (e.mover) {
            Mover still;
            still.metresPerStep = e.mover->metresPerStep;
            e.mover = still;
        }
        e.playerControlled = false;
        e.socialFight.reset();
        e.lovin.reset();
        e.kissDate.reset();
        e.concubineAsk.reset();
        if (!restoreEntity(to, e, error)) {
            return false;
        }
        const Entity there = idOf[i].second;
        // Ties to pawns who stayed on this map come back from when the pawn left it.
        if (Social* social = dst.try_get<Social>(there)) {
            const auto travelled = [&](Entity other) {
                return std::any_of(idOf.begin(), idOf.end(), [&](const std::pair<Entity, Entity>& p) { return p.second == other; });
            };
            for (const OpinionMemory& m : placeholders[i].social.memories) {
                if (dst.valid(m.other) && !travelled(m.other)) {
                    social->memories.push_back(m);
                }
            }
            for (const Bond& b : placeholders[i].social.bonds) {
                if (dst.valid(b.other) && !travelled(b.other)) {
                    social->bonds.push_back(b);
                }
            }
        }
        const auto drugs = from.drugs_->states().find(idOf[i].first);
        if (drugs != from.drugs_->states().end()) {
            to.drugs_->states()[there] = drugs->second;
        }
        const auto talents = from.talents_->states().find(idOf[i].first);
        if (talents != from.talents_->states().end()) {
            to.talents_->states()[there] = talents->second;
            to.talents_->applyLevel(there);  // before the refresh below
        }
        const auto abilities = from.abilities_->states().find(idOf[i].first);
        if (abilities != from.abilities_->states().end()) {
            to.abilities_->states()[there] = abilities->second;
            to.abilities_->freeMana = from.abilities_->freeMana;
            to.abilities_->noWait = from.abilities_->noWait;
            to.abilities_->foesCast = from.abilities_->foesCast;
            to.abilities_->allGuard = from.abilities_->allGuard;
        }
    }
    for (const auto& [here, there] : idOf) {
        (void)here;
        if (dst.all_of<Thing>(there) && dst.get<Thing>(there).category == ThingCategory::Pawn) {
            to.health_->refresh(there);
        }
    }
    for (const Entity root : roots) {
        made.push_back(remap(root));
    }
    // Gone from here: pawns kept as empty entities (with their ties) or destroyed; their gear and goods destroyed.
    for (const Entity e : moving) {
        from.jobs_->forget(e);
        from.fighters_->forget(e);
        from.raids_->forget(e);
        from.mentalBreaks_->forget(e);
        from.trade_->forget(e);
        from.convoys_->forget(e);
        from.traffic_->forget(e);
        from.caravans_->forget(e);
        from.pods_->forget(e);
        from.drugs_->states().erase(e);
        from.talents_->states().erase(e);
        from.abilities_->forget(e);
        from.spells_->forget(e);
        from.dread_->forget(e);
        from.frost_->forget(e);
        from.roots_->forget(e);
        from.blizzards_->forget(e);
        from.nova_->forget(e);
        from.waves_->forget(e);
    }
    for (const Entity e : moving) {
        const bool pawn = src.get<Thing>(e).category == ThingCategory::Pawn;
        if (keepPawns && pawn && std::find(roots.begin(), roots.end(), e) != roots.end()) {
            AwayPawn away;
            if (const Social* social = src.try_get<Social>(e)) {
                away.social = *social;
            }
            for (auto [id, pool] : src.storage()) {
                (void)id;
                if (pool.info() != entt::type_id<Entity>() && pool.contains(e)) {
                    pool.remove(e);
                }
            }
            src.emplace<AwayPawn>(e, std::move(away));
        }
    }
    for (const Entity e : moving) {
        if (src.all_of<Thing>(e)) {
            from.things_->destroy(e);
        }
    }
    return true;
}

SaveData SimSaveAccess::collect(const Sim& sim) {
    SaveData d;
    d.simVersion = kSimVersion;
    d.defsHash = sim.defs_->contentHash();
    d.settings = sim.settings_;
    d.wildAnimals = sim.settings_.wildAnimals;
    d.world = sim.settings_.world;
    d.worldHash = sim.worldHash_;
    d.animals = sim.animals_->saved();
    d.wildlife = sim.wildlife_->saved();
    d.husbandry = sim.husbandry_->saved();
    d.farming = sim.farming_->saved();
    d.breeding = sim.breeding_->saved();
    d.narrator = sim.narrator_->state();
    d.disasters = sim.disasters_->state();
    d.nature = sim.nature_->state();
    d.fire = sim.fire_->saved();
    d.gas = sim.gas_->saved();
    d.flood = sim.flood_->saved();
    for (int y = 0; y < sim.map_.height(); ++y) {
        for (int x = 0; x < sim.map_.width(); ++x) {
            if (sim.map_.geyser(CellPos{x, y, 0})) {
                d.geyserCells.push_back(CellPos{x, y, 0});
            }
        }
    }
    d.oil = sim.oil_->saved();
    d.fishing = sim.fishing_->saved();
    d.boats = sim.boats_->saved();
    d.seconds = sim.time_.seconds;
    d.steps = sim.time_.steps;
    d.dayMinutes = sim.time_.dayMinutes;
    d.towns = sim.towns_ ? sim.towns_->saveText() : std::string();
    d.calendarAcc = sim.calendarAcc_;
    d.rngState = sim.rng_.state();
    d.rngIncrement = sim.rng_.increment();
    d.groundHash = sim.groundHash_;
    d.stockpile = sim.stockpileCell_;
    for (const Entity pawn : sim.haulers_) {
        d.haulers.push_back(entt::to_integral(pawn));
    }
    d.hauls = sim.stats_.hauls;
    d.failedJobs = sim.stats_.failedJobs;
    d.repaths = sim.stats_.repaths;
    d.setupErrors = sim.setupErrors_;
    d.submitted = sim.submitted_;
    for (const auto& [id, command] : sim.pending_) {
        d.pending.push_back(SavePending{id, command});
    }
    d.commandLog = sim.commandLog_;
    d.checkpoints = sim.checkpoints_;
    d.outfits = sim.apparel_->outfits();
    d.nextOutfitId = sim.apparel_->nextOutfitId();

    const entt::registry& reg = sim.things_->registry();
    const auto* entities = reg.storage<Entity>();
    const size_t live = entities->free_list();
    for (size_t i = live; i < entities->size(); ++i) {
        d.freeIds.push_back(entt::to_integral(entities->data()[i]));
    }
    std::vector<Entity> ids(entities->data(), entities->data() + live);
    std::sort(ids.begin(), ids.end());
    d.entities.reserve(ids.size());
    for (const Entity e : ids) {
        SaveEntity out;
        collectEntity(sim, e, out);
        d.entities.push_back(std::move(out));
    }
    d.paths = sim.pathfinder_.saveState();
    d.danger = sim.dangerMaps_.saveState();
    d.nextZoneId = sim.zones_->nextId();
    for (const StockpileZone& zone : sim.zones_->stockpiles()) {
        SaveZone z;
        z.id = zone.id;
        z.priority = zone.priority;
        for (const DefId def : zone.disallowed) {
            z.disallowed.push_back(sim.defs_->get(def).defName());
        }
        z.cells = zone.cells;
        d.zones.push_back(std::move(z));
    }
    for (const auto& [pawn, s] : sim.drugs_->states()) {
        if (!sim.things_->exists(pawn)) {
            continue;  // a pawn that is gone: the load would forget it anyway
        }
        SaveDrugPawn saved;
        saved.pawn = pawn;
        saved.policy = s.policy;
        saved.searchAfter = s.searchAfter;
        saved.bingeUntil = s.bingeUntil;
        saved.bingeChemical = s.bingeChemical;
        for (const DrugPolicyEntry& e : s.edits) {
            saved.edits.push_back(SaveDrugEntry{e.drug, e.forAddiction, e.forJoy, e.scheduled, e.daysFrequency, e.moodBelow, e.joyBelow});
        }
        for (const ChemicalState& c : s.chemicals) {
            saved.chemicals.push_back(SaveDrugChemical{c.chemical, c.tolerance, c.addicted, c.need, c.progress, c.armed});
        }
        for (const DrugDose& dose : s.last) {
            saved.last.push_back(SaveDrugDose{dose.drug, dose.at});
        }
        d.drugPawns.push_back(std::move(saved));
    }
    std::vector<uint32_t> defIndexOf(sim.defs_->size(), UINT32_MAX);
    // The colony's own map keeps every plant, so a later version of the seed's rules never regrows a wood through a base.
    PlantChanges changed;
    d.plants.onlyChanges = d.world.joined && d.world.visit && sim.plants_->changes(changed);
    d.plants.origin = changed.origin;
    d.plants.hours = std::move(changed.hours);
    d.plants.growing = std::move(changed.growing);
    d.plants.bare = std::move(changed.bare);
    for (const PlantRecord& r : d.plants.onlyChanges ? changed.plants : sim.plants_->records()) {
        if (defIndexOf[r.def.value] == UINT32_MAX) {
            defIndexOf[r.def.value] = static_cast<uint32_t>(d.plants.defs.size());
            d.plants.defs.push_back(sim.defs_->get(r.def).defName());
        }
        d.plants.cells.push_back(static_cast<uint32_t>(r.cell));
        d.plants.defIndex.push_back(defIndexOf[r.def.value]);
        d.plants.growth.push_back(r.growth);
        d.plants.ageHours.push_back(r.ageHours);
        d.plants.damage.push_back(r.damage);
    }
    d.mineables.cavesKept = true;
    d.mineables.scars = sim.map_.scars();
    std::vector<uint32_t> rockIndexOf(sim.defs_->size(), UINT32_MAX);
    std::vector<MineableRecord> rock;
    d.mineables.onlyChanges = d.world.joined && d.world.visit && sim.mineables_->changes(rock, d.mineables.dug);
    if (!d.mineables.onlyChanges) {
        rock = sim.mineables_->records();
    }
    for (const MineableRecord& r : rock) {
        if (rockIndexOf[r.def.value] == UINT32_MAX) {
            rockIndexOf[r.def.value] = static_cast<uint32_t>(d.mineables.defs.size());
            d.mineables.defs.push_back(sim.defs_->get(r.def).defName());
        }
        d.mineables.cells.push_back(static_cast<uint32_t>(r.cell));
        d.mineables.defIndex.push_back(rockIndexOf[r.def.value]);
        d.mineables.hitPoints.push_back(r.hitPoints);
    }
    for (const auto& [cell, kind] : sim.designations_->all()) {
        d.designations.cells.push_back(static_cast<uint32_t>(cell));
        d.designations.kinds.push_back(static_cast<uint8_t>(kind));
    }
    d.research = sim.research_->ownState();
    d.ship = sim.ship_->state();
    d.starship = sim.starship_->saved();
    d.caravans = sim.caravans_->caravans();
    d.caravanNextId = sim.caravans_->nextId();
    d.podGroups = sim.pods_->groups();
    d.podFlights = sim.pods_->flights();
    d.podNextGroup = sim.pods_->nextGroupId();
    d.podNextFlight = sim.pods_->nextFlightId();
    d.glideTunes = sim.glide_->tunes();
    d.airdrops = sim.airdrop_->saved();
    d.moodWealth = sim.mood_->wealth();
    d.moodWealthAt = sim.mood_->wealthAt();
    d.travel = sim.travel_->state();
    for (const auto& [pawn, s] : sim.talents_->states()) {
        if (!sim.things_->exists(pawn)) {
            continue;  // a pawn that is gone: the load would forget it anyway
        }
        d.talentPawns.push_back(pawn);
        d.talentXp.push_back(s.xp);
        d.talentNames.emplace_back();
        d.talentRanks.emplace_back();
        for (const auto& [name, rank] : s.ranks) {
            d.talentNames.back().push_back(name);
            d.talentRanks.back().push_back(rank);
        }
        SaveData::TalentMoment& moment = d.talentMoments.emplace_back();
        for (const auto& [name, m] : s.moves) {
            moment.moves.push_back(name);
            moment.active.push_back(m.active);
            moment.cooldown.push_back(m.cooldown);
            moment.cooldownFrom.push_back(m.cooldownFrom);
            moment.spent.push_back(m.spent);
        }
        moment.barrier = s.barrier;
        moment.killLeft = s.killLeft;
        moment.stillFor = s.stillFor;
        moment.lastX = s.lastX;
        moment.lastY = s.lastY;
        moment.hurt = s.hurt;
        moment.bonus = s.bonusPoints;
    }
    d.driedCells = sim.map_.dried();
    d.levelled = sim.map_.levelState();
    d.earth = sim.map_.earthState();
    d.hasRoomStats = true;
    for (const auto& [cell, def] : sim.floors_->all()) {
        const auto stuff = sim.floors_->allStuff().find(cell);
        d.floors.push_back(SaveFloor{static_cast<uint32_t>(cell), sim.defs_->get(def).defName(),
                                     stuff == sim.floors_->allStuff().end() ? std::string() : sim.defs_->get(stuff->second).defName()});
    }
    d.filth = sim.filth_->state();
    d.roomStats = sim.roomStats_->state();
    d.roomTemperatures = sim.temperature_->roomTemperatures();
    d.thermostats = sim.temperature_->thermostats();
    d.godMode = sim.godMode_;
    d.devEvents = sim.devEvents_;
    for (const auto [e, spawned] : sim.things_->registry().view<const DevSpawned>().each()) {
        d.devSpawned.emplace_back(e, spawned.event);
    }
    std::sort(d.devSpawned.begin(), d.devSpawned.end());
    d.dev = sim.dev_;
    d.fastTravel = sim.fastTravel_;
    d.decks = sim.map_.decks();
    if (sim.trains_) {
        d.trains = sim.trains_->save();
    }
    if (sim.economy_) {
        d.economy = sim.economy_->state();
    }
    d.gatherings = sim.gatherings_->state();
    d.roads = sim.roads_->save();
    for (const auto [e, part] : sim.things_->registry().view<const PowerPart>().each()) {
        if (part.watts != 0.0) {
            d.powerWatts.emplace_back(e, part.watts);
        }
    }
    std::sort(d.powerWatts.begin(), d.powerWatts.end());
    d.wires = sim.wires_->save();
    d.abilities = sim.abilities_->save();
    d.spells = sim.spells_->save();
    d.dread = sim.dread_->save();
    d.rifts = sim.rifts_->save();
    d.frost = sim.frost_->save();
    d.cyclones = sim.cyclones_->save();
    d.volcano = sim.volcano_->save();
    d.gravity = sim.gravity_->save();
    d.portals = sim.portals_->save();
    d.struck = sim.things_->struck();
    d.held = sim.time_.held;
    d.timeStop = sim.timeStop_;
    d.stopped = sim.things_->stopped();
    d.freed = sim.things_->freed();
    d.loosed = sim.things_->loosed();
    d.surge = sim.surge_->save();
    d.roots = sim.roots_->save();
    d.meteors = sim.meteors_->save();
    d.waves = sim.waves_->save();
    d.blizzards = sim.blizzards_->save();
    d.nova = sim.nova_->save();
    d.focus.clear();
    for (const auto& [pawn, s] : sim.abilities_->states()) {
        d.focus.push_back({pawn, s.focus, {s.used.begin(), s.used.end()}});
    }
    d.martial = sim.martial_->save();
    d.abilityTuning = sim.abilityTuning_->changed();
    d.spareFriends = sim.spares_->friends;
    d.spareBuilt = sim.spares_->built;
    d.flung = sim.flung_->save();
    {
        // Only gifts still standing are kept (an id may have been reused since one went).
        const entt::registry& godReg = sim.things_->registry();
        std::erase_if(d.godMode.gifts, [&](Entity gift) { return !godReg.valid(gift) || !godReg.all_of<GodGift>(gift); });
    }
    d.upperFloors = sim.map_.upperFloorCells();
    for (const CellPos& c : d.upperFloors) {
        if (const DefId style = sim.map_.upperFloorStyle(c); style.valid()) {
            d.floorStyles.push_back(SaveData::SavedFloorStyle{c, sim.defs_->get(style).defName()});
        }
    }
    for (const Construction::DeferredPlan& p : sim.construction_->deferredPlans()) {
        d.deferredPlans.push_back(SaveData::SavedDeferredPlan{sim.defs_->get(p.def).defName(),
                                                             p.stuff.valid() ? sim.defs_->get(p.stuff).defName() : std::string(), p.cell,
                                                             static_cast<int>(p.rot)});
    }
    d.roofs = sim.roofCollapse_->state();
    d.roofMarks = sim.rooms_->roofMarks();
    d.pitchedRoofs = sim.pitchedRoofs_->state();
    d.glassStyles = sim.glassHouses_->styles();
    d.areas = sim.areas_->saved();
    d.departments = sim.departments_->saved();
    const StockSaved stock = sim.stock_->saved();
    d.nextStockOrder = stock.nextId;
    for (const StockOrder& o : stock.orders) {
        SaveData::SavedStockOrder s;
        s.order = o;
        s.order.bills.clear();
        s.item = sim.defs_->get(o.item).defName();
        s.about = o.about.valid() ? sim.defs_->get(o.about).defName() : std::string();
        for (const auto& [bench, bill] : o.bills) {
            s.benches.push_back(bench);
            s.bills.push_back(bill);
        }
        d.stockOrders.push_back(std::move(s));
    }
    d.landing = sim.landing_->saved();
    d.riding = sim.riding_->saved();
    d.mountCalls = sim.mountCalls_->state();
    d.nests = sim.nests_->nests();
    d.topTrees = sim.plants_->topTreeRecords();
    for (const auto& [corner, cm] : sim.map_.skyFill().corners) {
        d.topCorners.push_back({corner, cm});
    }
    for (const auto& [cell, cm] : sim.map_.skyFill().cells) {
        d.topCells.push_back({cell, cm});
    }
    d.aircraft = sim.aircraft_->saved();
    d.workFlights = sim.workFlights_->saved();
    d.mechOrder = sim.facilities_->mechOrder();
    d.severed = sim.health_->severedSaved();
    d.grime = sim.grime_->state();
    d.baseWear = sim.baseWear_->state();
    {
        const DeepResourcesSaved deep = sim.deepResources_->saved();
        std::unordered_map<uint32_t, uint32_t> indexOf;
        for (const DeepCell& c : deep.cells) {
            const auto it = indexOf.find(c.def.value);
            uint32_t index = 0;
            if (it == indexOf.end()) {
                index = static_cast<uint32_t>(d.deep.defs.size());
                indexOf[c.def.value] = index;
                d.deep.defs.push_back(sim.defs_->get(c.def).defName());
            } else {
                index = it->second;
            }
            d.deep.cells.push_back(static_cast<uint32_t>(c.cell));
            d.deep.defIndex.push_back(index);
            d.deep.units.push_back(c.units);
        }
        for (const DeepWork& w : deep.work) {
            d.deep.workAt.push_back(w.at);
            d.deep.work.push_back(w.work);
            d.deep.tune.push_back(w.tune.valid() ? sim.defs_->get(w.tune).defName() : std::string());
        }
        d.deep.rngState = deep.rngState;
        d.deep.rngIncrement = deep.rngIncrement;
        d.deep.found = deep.found;
        d.deep.portions = deep.portions;
    }
    d.raids = sim.raids_->state();
    d.squads = sim.squads_->state();
    d.party = sim.party_->state();
    d.commander = sim.commander_->state();
    d.mounds = sim.mounds_->state();
    d.insectLair = sim.settings_.insectLair;
    d.volcanoHere = sim.settings_.volcano;
    d.lairAt = sim.settings_.lairAt;
    d.skyTown = sim.map_.skyRocks().townIsland() != nullptr ? sim.settings_.town : std::string();
    d.lair = sim.lair_->state();
    d.quests = sim.quests_->state();
    d.newcomers = sim.newcomers_->state();
    std::erase_if(d.newcomers.seekers, [&](const NewcomerState::Seeker& s) { return !sim.things_->registry().valid(s.pawn); });
    d.sites = sim.sites_->state();
    d.clusters = sim.clusters_->state();
    for (const SkyFall& f : d.clusters.falls) {
        d.fallDefs.emplace_back(sim.defs_->get(f.def).defName(), f.stuff.valid() ? sim.defs_->get(f.stuff).defName() : std::string());
    }
    d.spoilageState = sim.spoilage_->state();
    d.craftingState = sim.crafting_->state();
    d.trade = sim.trade_->state();
    d.arena = sim.arena_->state();
    d.cityLife = sim.cityLife_->state();
    if (sim.cityDamage_) {
        d.cityDamage = sim.cityDamage_->marks();
    }
    d.customs = sim.customs_->state();
    d.caller = sim.caller_->state();
    for (const OtherMap& m : sim.otherMaps_) {
        d.maps.push_back(SaveOtherMap{m.tile, m.madeAt, saveSim(*m.sim)});
    }
    d.asleep = sim.sleepingMaps();
    d.freshPrint = sim.freshPrint_;
    d.chases = sim.chases_;
    for (const ShuttleTrip& t : sim.shuttleTrips_) {
        d.shuttleTrips.push_back(t);
    }
    d.assault = sim.assault_;
    d.allies = sim.allies_->state();
    d.convoys = sim.convoys_->saveState();
    d.traffic = sim.traffic_->state();
    for (const auto [e, folk] : sim.things_->registry().view<const TrainFolk>().each()) {
        d.trainFolk.emplace_back(e, folk);
    }
    std::sort(d.trainFolk.begin(), d.trainFolk.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    d.trainPeopled.assign(sim.trainPeopled_.begin(), sim.trainPeopled_.end());
    d.trainStood.assign(sim.trainStood_.begin(), sim.trainStood_.end());
    d.razedTiles = sim.razedTiles_;
    {
        const WeatherState state = sim.weather_->state();
        const auto nameOf = [&](DefId def) { return def.valid() ? sim.defs_->get(def).defName() : std::string(); };
        d.weather.current = nameOf(state.current);
        d.weather.previous = nameOf(state.previous);
        d.weather.startedAt = state.startedAt;
        d.weather.endsAt = state.endsAt;
        d.weather.rngState = state.rngState;
        d.weather.rngIncrement = state.rngIncrement;
        for (const WeatherSnowRecord& r : sim.weather_->snowRecords()) {
            d.weather.snowCells.push_back(static_cast<uint32_t>(r.cell));
            d.weather.snowDepth.push_back(r.depth);
        }
    }
    return d;
}

bool SimSaveAccess::restore(Sim& sim, SaveData& d, std::string& error) {
    using Traits = entt::entt_traits<Entity>;
    Things& things = *sim.things_;
    entt::registry& reg = things.registry();

    // The ids: every slot from 0 up is either a live thing or a free id.
    const size_t slots = d.entities.size() + d.freeIds.size();
    std::vector<uint32_t> idOfSlot(slots, 0);
    std::vector<uint8_t> slotUsed(slots, 0);
    std::vector<uint8_t> slotFree(slots, 0);
    const auto claim = [&](uint32_t id, bool isFree) {
        const size_t slot = static_cast<size_t>(Traits::to_entity(static_cast<Entity>(id)));
        if (slot >= slots || slotUsed[slot] != 0) {
            return false;
        }
        slotUsed[slot] = 1;
        slotFree[slot] = isFree ? 1 : 0;
        idOfSlot[slot] = id;
        return true;
    };
    for (const SaveEntity& e : d.entities) {
        if (!claim(e.id, false)) {
            error = "the save file's thing ids don't add up";
            return false;
        }
    }
    for (const uint32_t id : d.freeIds) {
        if (!claim(id, true)) {
            error = "the save file's thing ids don't add up";
            return false;
        }
    }
    // Free ids are made one version back and destroyed again, which brings them to the saved
    // version, and destroying them last-first puts them back in the saved reuse order.
    for (size_t slot = 0; slot < slots; ++slot) {
        Entity hint = static_cast<Entity>(idOfSlot[slot]);
        if (slotFree[slot] != 0) {
            hint = Traits::construct(Traits::to_entity(hint), static_cast<Traits::version_type>(Traits::to_version(hint) - 1));
        }
        if (reg.create(hint) != hint) {
            error = "could not restore the thing ids";
            return false;
        }
    }
    for (size_t i = d.freeIds.size(); i-- > 0;) {
        const Entity saved = static_cast<Entity>(d.freeIds[i]);
        reg.destroy(Traits::construct(Traits::to_entity(saved), static_cast<Traits::version_type>(Traits::to_version(saved) - 1)));
    }
    const auto* entities = std::as_const(reg).storage<Entity>();
    bool idsRestored = entities->free_list() == d.entities.size() && entities->size() == slots;
    for (size_t i = 0; idsRestored && i < d.freeIds.size(); ++i) {
        idsRestored = entt::to_integral(entities->data()[d.entities.size() + i]) == d.freeIds[i];
    }
    if (!idsRestored) {
        error = "could not restore the thing ids";
        return false;
    }

    // Components. A thing's def is looked up by name; the rest is copied back.
    for (SaveEntity& e : d.entities) {
        e.martial = std::any_of(d.martial.begin(), d.martial.end(), [&](const MartialMove& m) { return entt::to_integral(m.pawn) == e.id; });
        if (!restoreEntity(sim, e, error)) {
            return false;
        }
    }
    sim.animals_->restore(d.animals);
    if (!sim.wildlife_->restore(std::move(d.wildlife), error)) {
        return false;
    }
    if (!sim.husbandry_->restore(d.husbandry, error)) {
        return false;
    }
    sim.breeding_->restore(d.breeding);
    if (d.hasNarrator && !sim.narrator_->restore(d.narrator, error)) {
        return false;
    }
    if (d.hasDisasters) {
        sim.disasters_->restore(d.disasters);
    }
    if (d.hasNature) {
        sim.nature_->restore(d.nature);
    }
    if (!sim.farming_->restore(d.farming, error)) {
        return false;
    }
    {
        // Before the bodies are worked out: her level gives hit points and some talents change what wounds do to her.
        // Talents of a pawn that is gone, or of a talent the data files dropped, are forgotten.
        sim.talents_->states().clear();
        for (size_t i = 0; i < d.talentPawns.size(); ++i) {
            if (!sim.things_->exists(d.talentPawns[i])) {
                continue;
            }
            TalentState state;
            state.xp = std::max<int64_t>(0, d.talentXp[i]);
            for (size_t k = 0; k < d.talentNames[i].size(); ++k) {
                const TalentDef* talent = sim.talents_->find(d.talentNames[i][k]);
                if (talent != nullptr && d.talentRanks[i][k] > 0) {
                    state.ranks[talent->defName] = std::min(d.talentRanks[i][k], talent->maxRank);
                }
            }
            if (i < d.talentMoments.size()) {
                const SaveData::TalentMoment& moment = d.talentMoments[i];
                for (size_t k = 0; k < moment.moves.size(); ++k) {
                    const TalentDef* talent = sim.talents_->find(moment.moves[k]);
                    if (talent != nullptr && talent->isMove) {
                        state.moves[moment.moves[k]] = TalentMoveState{std::max(0, moment.active[k]), std::max(0, moment.cooldown[k]), std::max(0, moment.cooldownFrom[k]),
                                                                                   k < moment.spent.size() ? std::clamp(moment.spent[k], 0.0f, 1.0f) : 0.0f};
                    }
                }
                state.barrier = moment.barrier;
                state.killLeft = moment.killLeft;
                state.stillFor = moment.stillFor;
                state.lastX = moment.lastX;
                state.lastY = moment.lastY;
                state.hurt = moment.hurt;
                state.bonusPoints = std::max(0, moment.bonus);
            }
            sim.talents_->states()[d.talentPawns[i]] = std::move(state);
            sim.talents_->applyLevel(d.talentPawns[i], false);
        }
    }
    sim.health_->refreshAll();
    if (!sim.sites_->restoreGround(d.sites, error)) {
        return false;
    }
    // The rock as it was mined, before the buildings: one may stand where rock was.
    if (d.hasRock) {
        std::vector<MineableRecord> records;
        for (size_t i = 0; i < d.mineables.cells.size(); ++i) {
            if (d.mineables.defIndex[i] >= d.mineables.defs.size() || d.mineables.hitPoints[i] > 65535) {
                error = "the save has rock of an unknown kind";
                return false;
            }
            const DefId def = sim.defs_->idOf("Things", d.mineables.defs[d.mineables.defIndex[i]]);
            records.push_back(MineableRecord{static_cast<int>(d.mineables.cells[i]), def, static_cast<uint16_t>(d.mineables.hitPoints[i])});
        }
        if (!(d.mineables.onlyChanges ? sim.mineables_->restoreChanges(records, d.mineables.dug)
                                       : sim.mineables_->restore(records, d.mineables.cavesKept))) {
            error = "the save has rock the data files can't place";
            return false;
        }
        if (!sim.map_.restoreScars(d.mineables.scars)) {
            error = "the save has a cave scar off the map";
            return false;
        }
    }
    // Upper floors before the buildings that stand on them.
    for (const CellPos& c : d.upperFloors) {
        if (!sim.map_.setUpperFloor(c, true)) {
            error = "the save has an upper floor outside the map";
            return false;
        }
    }
    for (const SaveData::SavedFloorStyle& f : d.floorStyles) {
        sim.map_.setUpperFloorStyle(f.cell, sim.defs_->idOf("Things", f.def));  // a def gone since: a plain ceiling
    }
    {
        std::vector<Construction::DeferredPlan> plans;
        for (const SaveData::SavedDeferredPlan& p : d.deferredPlans) {
            const DefId def = sim.defs_->idOf("Things", p.def);
            if (def.valid() && sim.map_.inBounds(p.cell) && p.rot >= 0 && p.rot <= 3) {
                plans.push_back(Construction::DeferredPlan{def, p.stuff.empty() ? DefId{} : sim.defs_->idOf("Things", p.stuff), p.cell,
                                                           static_cast<Rot4>(p.rot)});
            }
        }
        sim.construction_->restoreDeferredPlans(std::move(plans));
    }
    // From the ground up: an upper storey's wall stands on the wall under it, which may be the younger of the two.
    for (int level = 0; level < sim.map_.levels(); ++level) {
        for (const SaveEntity& e : d.entities) {
            if (!e.position || cellOf(*e.position).level != level || things.relink(static_cast<Entity>(e.id))) {
                continue;
            }
            const CellPos at = cellOf(*e.position);
            const Def* wall = e.thing ? sim.defs_->find("Things", e.thing->def) : nullptr;
            if (level > 0 && wall != nullptr && wall->flag("building.holdsRoof") && wall->has("visual.link") && sim.map_.inBounds(at) &&
                sim.map_.terrain(at) == Terrain::Air && sim.map_.buildingAt(at) == kNoEntity) {
                things.destroy(static_cast<Entity>(e.id));  // left hanging when the wall under it went (games up to 12-25)
                continue;
            }
            error = "the save has a building that no longer fits on the map: " + (e.thing ? e.thing->def : std::string("?")) + " at " +
                    std::to_string(at.x) + ", " + std::to_string(at.y) + ", level " + std::to_string(at.level);
            return false;
        }
    }

    // The bridges lie again: each deck at the height it had, not at the one it would be built at today.
    for (const auto& [cell, height] : d.decks) {
        if (!sim.map_.restoreDeck(cell, height)) {
            error = "the save has a bridge deck off the map";
            return false;
        }
    }

    // Things worn, held or bagged by a pawn that is gone (games saved before Things::destroy took them along) go too.
    for (const SaveEntity& e : d.entities) {
        if (e.equippedBy && e.equippedBy->pawn != kNoEntity && !reg.valid(e.equippedBy->pawn)) {
            things.destroy(static_cast<Entity>(e.id));
        }
    }

    // Everything a thing names must exist.
    const auto exists = [&](Entity e) { return e == kNoEntity || reg.valid(e); };
    // What a job or a cast is about may have been destroyed this very step (its owner notices on the next one), so
    // it only has to be a thing there once was: its id stays unused after loading just as it was before.
    const auto existed = [&](Entity e) {
        return e == kNoEntity || static_cast<size_t>(entt::to_entity(e)) < std::as_const(reg).storage<Entity>()->size();
    };
    for (const SaveEntity& e : d.entities) {
        if (!reg.valid(static_cast<Entity>(e.id))) {
            continue;  // left out just above
        }
        bool gearExists = true;
        if (e.gear) {
            const Gear& gear = reg.get<Gear>(static_cast<Entity>(e.id));
            gearExists = exists(gear.weapon) && exists(gear.offhand);
            for (const Entity a : gear.apparel) {
                gearExists = gearExists && a != kNoEntity && reg.valid(a);
            }
            for (const Entity a : gear.stowed) {
                gearExists = gearExists && a != kNoEntity && reg.valid(a);
            }
            for (const Entity a : gear.inventory) {
                gearExists = gearExists && a != kNoEntity && reg.valid(a);
            }
        }
        if ((e.worker && (!existed(e.worker->job.thing) || !existed(e.worker->job.chair) ||
                          !existed(e.worker->job.site))) ||
            (e.carrying && !exists(e.carrying->thing)) || !gearExists || (e.equippedBy && !exists(e.equippedBy->pawn)) || (e.biocode && !exists(e.biocode->owner)) ||
            (e.casting && !existed(e.casting->c.target))) {
            error = "the save has a thing that names another thing that doesn't exist";
            return false;
        }
        if (e.bed) {
            // An owner that is gone (destroyed as the game was saved, or in a game from before beds were freed) is
            // struck off, as the job system does every step.
            std::vector<Entity>& owners = reg.get<Bed>(static_cast<Entity>(e.id)).owners;
            owners.erase(std::remove_if(owners.begin(), owners.end(), [&](Entity owner) { return !reg.valid(owner); }), owners.end());
        }
    }
    // At most one controlled pawn, and it must be one a command could have taken over.
    int controlled = 0;
    for (const SaveEntity& e : d.entities) {
        if (e.playerControlled) {
            ++controlled;
            if (!e.position || !e.mover || !e.colonist || !e.worker) {
                error = "the save has a controlled pawn that isn't a colonist on the map";
                return false;
            }
        }
    }
    if (controlled > 1) {
        error = "the save has more than one controlled pawn";
        return false;
    }
    sim.haulers_.clear();
    for (const uint32_t id : d.haulers) {
        const Entity pawn = static_cast<Entity>(id);
        if (!reg.valid(pawn) || !reg.all_of<Position, Mover, Worker>(pawn)) {
            error = "the save lists a hauler that isn't a pawn who works";
            return false;
        }
        sim.haulers_.push_back(pawn);
    }
    // Zones, then the path queue once every building is back, then the jobs that wait on it.
    std::vector<StockpileZone> zones;
    for (SaveZone& z : d.zones) {
        StockpileZone zone;
        zone.id = z.id;
        zone.priority = z.priority;
        for (const std::string& name : z.disallowed) {
            const DefId def = sim.defs_->idOf(kSaveThingsKind, name);
            if (def.valid()) {  // a def the data files dropped can't be stored anyway
                zone.disallowed.push_back(def);
            }
        }
        zone.cells = std::move(z.cells);
        zones.push_back(std::move(zone));
    }
    if (!sim.zones_->restore(std::move(zones), d.nextZoneId, error)) {
        return false;
    }
    {
        // Older saves have no plants: the map starts bare. Before the path queue: tree trunks are path costs
        // (Map::groundTrunks), and a half-done search is redone on the saved map.
        std::vector<PlantRecord> records;
        for (size_t i = 0; i < d.plants.cells.size(); ++i) {
            if (d.plants.defIndex[i] >= d.plants.defs.size()) {
                error = "the save has a plant of an unknown kind";
                return false;
            }
            const DefId def = sim.defs_->idOf("Things", d.plants.defs[d.plants.defIndex[i]]);
            records.push_back(PlantRecord{static_cast<int>(d.plants.cells[i]), def, d.plants.growth[i], d.plants.ageHours[i],
                                          i < d.plants.damage.size() ? d.plants.damage[i] : 0u});
        }
        bool restored = false;
        if (d.plants.onlyChanges) {
            PlantChanges changed;
            changed.origin = d.plants.origin;
            changed.hours = std::move(d.plants.hours);
            changed.growing = std::move(d.plants.growing);
            changed.bare = std::move(d.plants.bare);
            changed.plants = std::move(records);
            bool sameLand = true;
            restored = sim.plants_->restoreChanges(changed, sameLand);
        } else {
            restored = sim.plants_->restore(records);
        }
        if (!restored) {
            error = "the save has a plant the data files can't place";
            return false;
        }
        Map::SkyFill fill;
        for (const std::array<int, 2>& p : d.topCorners) {
            fill.corners[p[0]] = p[1];
        }
        for (const std::array<int, 2>& p : d.topCells) {
            fill.cells[p[0]] = p[1];
        }
        if (!sim.plants_->restoreTopTrees(d.topTrees) || !sim.map_.restoreSkyFill(fill)) {
            error = "the save has a tree or ground on a floating rock this map doesn't have";
            return false;
        }
    }
    // Before the path queue: a half-done search that pays for danger is redone on the saved maps.
    if (!sim.dangerMaps_.loadState(d.danger, error)) {
        return false;
    }
    sim.fire_->layerFrom(d.fire);  // the same for one that goes round a fire
    if (!sim.volcano_->restore(d.volcano)) {  // or round lava
        error = "the save file has lava off the map";
        return false;
    }
    if (!sim.pathfinder_.loadState(std::move(d.paths), error)) {
        return false;
    }
    for (const CellPos& c : d.geyserCells) {
        if (c.level != 0 || !sim.map_.inBounds(c)) {
            error = "the save has a steam vent outside the map";
            return false;
        }
        sim.map_.setGeyser(c, true);
    }
    if (!sim.construction_->afterLoad(error)) {
        return false;
    }
    if (d.ventsSaved) {  // exactly those: a geyser put down on ground without a vent has none after loading either
        for (int y = 0; y < sim.map_.height(); ++y) {
            for (int x = 0; x < sim.map_.width(); ++x) {
                const CellPos c{x, y, 0};
                if (sim.map_.geyser(c) && std::find(d.geyserCells.begin(), d.geyserCells.end(), c) == d.geyserCells.end()) {
                    sim.map_.setGeyser(c, false);
                }
            }
        }
    }
    if (!sim.jobs_->afterLoad(error)) {
        return false;
    }
    if (!sim.fighters_->afterLoad(error)) {
        return false;
    }
    if (!sim.mentalBreaks_->afterLoad(error)) {
        return false;
    }
    if (!sim.inspirations_->afterLoad(error)) {
        return false;
    }
    if (d.stockpile && !sim.map_.inBounds(*d.stockpile)) {
        error = "the save has a stockpile outside the map";
        return false;
    }
    for (const SavePending& p : d.pending) {
        if (p.id == 0 || p.id > d.submitted) {
            error = "the save has a queued command with an impossible number";
            return false;
        }
    }

    if (d.hasRock) {
        std::vector<std::pair<int, DesignationKind>> marks;
        for (size_t i = 0; i < d.designations.cells.size(); ++i) {
            if (d.designations.kinds[i] > static_cast<uint8_t>(DesignationKind::RemoveCeiling)) {
                error = "the save has a bad designation";
                return false;
            }
            marks.emplace_back(static_cast<int>(d.designations.cells[i]), static_cast<DesignationKind>(d.designations.kinds[i]));
        }
        if (!sim.designations_->restore(marks)) {
            error = "the save has a designation off the map";
            return false;
        }
    }
    {
        // A project the data files dropped is forgotten; a save from before research starts with none done.
        ResearchState research = d.research;
        const ResearchSystem& known = *sim.research_;
        research.done.erase(std::remove_if(research.done.begin(), research.done.end(),
                                           [&](const std::string& n) { return known.find(n) == nullptr; }),
                            research.done.end());
        for (auto it = research.progress.begin(); it != research.progress.end();) {
            it = known.find(it->first) == nullptr ? research.progress.erase(it) : std::next(it);
        }
        if (known.find(research.current) == nullptr) {
            research.current.clear();
        }
        sim.research_->state() = std::move(research);
    }
    for (const Squad& squad : d.raids.squads) {
        for (const Entity m : squad.members) {
            if (!reg.valid(m) || !reg.all_of<Raider>(m)) {
                error = "the save has a raid squad with a pawn that isn't there";
                return false;
            }
            const Raider& raider = reg.get<Raider>(m);
            if ((raider.loot != kNoEntity && !reg.valid(raider.loot)) || (raider.goalThing != kNoEntity && !reg.valid(raider.goalThing))) {
                error = "the save has a raider after something that isn't there";
                return false;
            }
        }
    }
    if (!sim.raids_->restore(std::move(d.raids), error)) {
        return false;
    }
    if (!sim.squads_->restore(std::move(d.squads), error)) {
        return false;
    }
    sim.party_->state() = std::move(d.party);
    if (!sim.commander_->restore(std::move(d.commander), error)) {
        return false;
    }
    if (!sim.mounds_->restore(std::move(d.mounds), error)) {
        return false;
    }
    if (!sim.lair_->restore(std::move(d.lair), error)) {
        return false;
    }
    for (Visit& visit : d.trade.visits) {
        // Walked off the map just before the save: games up to 2026-12-24 kept the name a while.
        visit.members.erase(std::remove_if(visit.members.begin(), visit.members.end(), [&](Entity m) { return !reg.valid(m); }), visit.members.end());
        for (const Entity m : visit.members) {
            // A settlement's people fighting the colony are no visitors any more (TradeSystem::defend).
            const bool fighting = visit.phase == VisitPhase::Defending;
            const bool armed = std::any_of(d.cityLife.up.begin(), d.cityLife.up.end(), [&](const CityGuardUp& u) { return u.pawn == m; });  // CityLife::raise
            if (!fighting && !armed && !reg.all_of<Visitor>(m)) {
                error = "the save has a visit of " + visit.faction + " with a pawn that is no visitor (stage " + std::to_string(static_cast<int>(visit.phase)) + ")";
                return false;
            }
        }
        if (visit.trader != kNoEntity && !reg.valid(visit.trader)) {
            visit.trader = kNoEntity;  // walked off the map just before the save: games up to 2026-12-22 kept the name a while
        }
    }
    if (!sim.trade_->restore(std::move(d.trade), error)) {
        return false;
    }
    if (!sim.allies_->restore(std::move(d.allies), error)) {
        return false;
    }
    if (!sim.convoys_->restore(std::move(d.convoys), error)) {
        return false;
    }
    if (sim.cityDamage_) {
        sim.cityDamage_->restore(d.cityDamage, d.seconds);
    }
    if (!sim.cityLife_->restore(std::move(d.cityLife), error)) {
        return false;
    }
    if (!sim.arena_->restore(std::move(d.arena), error)) {
        return false;
    }
    // A quest keeps the ids of people who are gone (a butchered or burned body) as the running game does; dropping them here made a
    // loaded game hash differently from the one it was saved from. The quest checks each one is alive before using it.
    sim.quests_->state() = std::move(d.quests);
    for (const NewcomerState::Seeker& s : d.newcomers.seekers) {
        if (!sim.things_->registry().valid(s.pawn)) {
            error = "the save file has a bad newcomer";
            return false;
        }
    }
    sim.newcomers_->state() = std::move(d.newcomers);
    if (!sim.starship_->restore(std::move(d.starship), error)) {
        return false;
    }
    if (!sim.ship_->restore(std::move(d.ship), error)) {
        return false;
    }
    sim.mood_->restoreWealth(d.moodWealth, d.moodWealthAt);  // an older save measures it again at once
    if (!sim.travel_->restore(std::move(d.travel), error)) {
        return false;
    }
    if (!sim.caravans_->restore(std::move(d.caravans), d.caravanNextId, error)) {
        return false;
    }
    if (!sim.traffic_->restore(std::move(d.traffic), error)) {
        return false;
    }
    for (const auto& [e, folk] : d.trainFolk) {
        if (!sim.things_->registry().valid(e)) {
            error = "the save file has a bad passenger";
            return false;
        }
        sim.things_->registry().emplace_or_replace<TrainFolk>(e, folk);
    }
    sim.trainPeopled_ = std::map<uint32_t, int64_t>(d.trainPeopled.begin(), d.trainPeopled.end());
    sim.trainStood_ = std::map<uint32_t, int>(d.trainStood.begin(), d.trainStood.end());
    sim.glide_->resetTunes();
    for (const GlideTune& t : d.glideTunes) {
        sim.glide_->tune(t.key, t.value);
    }
    if (!sim.pods_->restore(std::move(d.podGroups), std::move(d.podFlights), d.podNextGroup, d.podNextFlight, error)) {
        return false;
    }
    for (SaveOtherMap& m : d.maps) {
        LandPlace place;
        int size = 0;
        if (sim.tilePlace(m.tile, place.x, place.y, size)) {
            place.land = sim.outerLand_.get();
            place.z = sim.tileRise(m.tile);
        }
        SaveLoadResult loaded = loadSim(m.save, sim.defs_, place);
        if (!loaded.sim) {
            error = "the save's map of world tile " + std::to_string(m.tile) + " doesn't load: " + loaded.error;
            return false;
        }
        loaded.sim->trade_->setGoodwillOwner(sim.trade_.get());
        loaded.sim->trade_->setEconomy(sim.economy_.get(), m.tile);
        loaded.sim->convoys_->setEconomy(sim.economy_.get(), loaded.sim->world_.get(), m.tile, false);
        loaded.sim->traffic_->setEconomy(sim.economy_.get(), loaded.sim->world_.get(), m.tile, false);
        loaded.sim->traffic_->setOwner(sim.traffic_.get());
        loaded.sim->caller_->setOwner(sim.caller_.get());
        loaded.sim->shareStarshipDeck(sim);
        loaded.sim->shareThreat(sim);
        loaded.sim->shareStory(sim);
        loaded.sim->allies_->setOwner(sim.allies_.get());
        loaded.sim->wildlife_->setOwner(sim.wildlife_.get());
        sim.otherMaps_.push_back(OtherMap{m.tile, m.madeAt, std::move(loaded.sim)});
    }
    sim.sleeping_ = std::move(d.asleep);
    sim.freshPrint_ = d.freshPrint;
    sim.chases_ = std::move(d.chases);
    for (const StoryVillage& v : sim.quests_->state().villages) {
        sim.settleVillage(v);  // the world is made anew from its seed, without them
    }
    sim.shuttleTrips_ = std::move(d.shuttleTrips);
    if (!sim.sites_->restore(std::move(d.sites), error)) {
        return false;
    }
    sim.assault_ = std::move(d.assault);
    std::sort(d.razedTiles.begin(), d.razedTiles.end());
    sim.razedTiles_ = std::move(d.razedTiles);
    sim.apparel_->restoreOutfits(std::move(d.outfits), d.nextOutfitId);
    if (d.hasWeather) {
        WeatherState state;
        state.current = d.weather.current.empty() ? DefId{} : sim.defs_->idOf("Weathers", d.weather.current);
        state.previous = d.weather.previous.empty() ? DefId{} : sim.defs_->idOf("Weathers", d.weather.previous);
        state.startedAt = d.weather.startedAt;
        state.endsAt = d.weather.endsAt;
        state.rngState = d.weather.rngState;
        state.rngIncrement = d.weather.rngIncrement;
        std::vector<WeatherSnowRecord> snow;
        for (size_t i = 0; i < d.weather.snowCells.size(); ++i) {
            if (d.weather.snowDepth[i] > 65535) {
                error = "the save has snow that is too deep";
                return false;
            }
            snow.push_back(WeatherSnowRecord{static_cast<int>(d.weather.snowCells[i]), static_cast<uint16_t>(d.weather.snowDepth[i])});
        }
        if ((!d.weather.current.empty() && !state.current.valid()) || (!d.weather.previous.empty() && !state.previous.valid()) ||
            !sim.weather_->restore(state, snow, d.seconds)) {
            error = "the save has weather the data files can't place";
            return false;
        }
    } else {
        // A save from before the weather: it begins clear at the time the game had reached.
        sim.weather_->restore(sim.weather_->state(), {}, d.seconds);
    }
    {
        // Drug records of a pawn that is gone are forgotten; so is a policy, chemical or drug the data files dropped.
        sim.drugs_->states().clear();
        for (const SaveDrugPawn& saved : d.drugPawns) {
            if (!sim.things_->exists(saved.pawn)) {
                continue;
            }
            DrugState state;
            state.policy = sim.drugs_->policyNamed(saved.policy) != nullptr ? saved.policy : std::string();
            state.searchAfter = saved.searchAfter;
            if (saved.bingeUntil > 0 && sim.drugs_->chemicalIndex(saved.bingeChemical) >= 0) {
                state.bingeUntil = saved.bingeUntil;
                state.bingeChemical = saved.bingeChemical;
            }
            for (const SaveDrugEntry& e : saved.edits) {
                if (sim.drugs_->kindOf(sim.defs_->idOf("Things", e.drug)) != nullptr) {
                    state.edits.push_back(DrugPolicyEntry{e.drug, e.forAddiction, e.forJoy, e.scheduled, e.daysFrequency, e.moodBelow, e.joyBelow});
                }
            }
            for (const SaveDrugChemical& c : saved.chemicals) {
                if (sim.drugs_->chemicalIndex(c.chemical) >= 0) {
                    state.chemicals.push_back(ChemicalState{c.chemical, c.tolerance, c.addicted, c.need, c.progress, c.armed});
                }
            }
            for (const SaveDrugDose& dose : saved.last) {
                if (sim.drugs_->kindOf(sim.defs_->idOf("Things", dose.drug)) != nullptr) {
                    state.last.push_back(DrugDose{dose.drug, dose.at});
                }
            }
            std::sort(state.edits.begin(), state.edits.end(), [](const DrugPolicyEntry& a, const DrugPolicyEntry& b) { return a.drug < b.drug; });
            std::sort(state.chemicals.begin(), state.chemicals.end(), [](const ChemicalState& a, const ChemicalState& b) { return a.chemical < b.chemical; });
            std::sort(state.last.begin(), state.last.end(), [](const DrugDose& a, const DrugDose& b) { return a.drug < b.drug; });
            sim.drugs_->states()[saved.pawn] = std::move(state);
        }
    }
    sim.time_.seconds = d.seconds;
    sim.time_.steps = d.steps >= 0 ? d.steps : d.seconds;
    sim.time_.tick = true;
    sim.time_.dayMinutes = std::clamp(d.dayMinutes, kBaseDayMinutes, kMaxDayMinutes);
    for (size_t i = 0; i < d.clusters.falls.size() && i < d.fallDefs.size(); ++i) {
        d.clusters.falls[i].def = sim.defs_->idOf("Things", d.fallDefs[i].first);
        d.clusters.falls[i].stuff = sim.defs_->idOf("Things", d.fallDefs[i].second);
    }
    d.clusters.falls.erase(std::remove_if(d.clusters.falls.begin(), d.clusters.falls.end(), [](const SkyFall& f) { return !f.def.valid(); }),
                           d.clusters.falls.end());  // of a def that is gone
    sim.clusters_->restore(d.clusters);
    sim.disasters_->applyConditions();
    sim.towns_.reset();
    if (!d.towns.empty()) {
        auto brain = std::make_unique<TownBrain>(sim.defs_);
        std::string townError;
        if (brain->loadText(d.towns, townError)) {
            entt::registry& townReg = sim.things_->registry();
            for (const auto& [bits, townId] : brain->owned()) {
                const Entity owned = static_cast<Entity>(static_cast<std::underlying_type_t<Entity>>(bits));
                if (townReg.valid(owned)) {
                    townReg.emplace_or_replace<TownOwned>(owned, TownOwned{townId});
                }
            }
            sim.towns_ = std::move(brain);
            sim.townsAfterLoad();
        }
    }
    sim.calendarAcc_ = std::clamp(d.calendarAcc, 0, sim.time_.dayMinutes - 1);
    sim.rng_.restore(d.rngState, d.rngIncrement);
    sim.stockpileCell_ = d.stockpile;
    sim.stats_.hauls = d.hauls;
    sim.stats_.failedJobs = d.failedJobs;
    sim.stats_.repaths = d.repaths;
    sim.setupErrors_ = d.setupErrors;
    sim.submitted_ = d.submitted;
    sim.pending_.clear();
    for (SavePending& p : d.pending) {
        sim.pending_.emplace_back(p.id, std::move(p.command));
    }
    sim.commandLog_ = std::move(d.commandLog);
    sim.checkpoints_ = std::move(d.checkpoints);
    // A door that was open when the game was saved doesn't block sight.
    for (const auto [entity, door, footprint] : reg.view<const Door, const Footprint>().each()) {
        if (door.open) {
            setDoorSight(sim.map_, footprint, true);
        } else if (door.order == DoorOrder::StayShut && door.progress == 0) {
            setDoorPassage(sim.map_, entity, footprint, Passage::Blocked);
        }
    }
    sim.map_.restoreDried(d.driedCells);
    if (!sim.map_.restoreLevelState(d.levelled)) {
        error = "the save has levelled ground off the map";
        return false;
    }
    if (!sim.map_.restoreEarthState(d.earth)) {
        error = "the save has earthworks off the map";
        return false;
    }
    if (d.hasRoomStats) {
        std::vector<std::pair<int, DefId>> floors;
        for (const SaveFloor& f : d.floors) {
            floors.emplace_back(static_cast<int>(f.cell), sim.defs_->idOf("Terrain", f.def));
        }
        if (!sim.floors_->restore(floors)) {
            error = "the save has a floor the data files can't place";
            return false;
        }
        std::vector<std::pair<int, DefId>> floorStuff;
        for (const SaveFloor& f : d.floors) {
            if (!f.stuff.empty()) {
                floorStuff.emplace_back(static_cast<int>(f.cell), sim.defs_->idOf("Things", f.stuff));
            }
        }
        sim.floors_->restoreStuff(floorStuff);
        if (!sim.filth_->restore(d.filth, error) || !sim.roomStats_->restore(d.roomStats, error)) {
            return false;
        }
    }
    if (!sim.grime_->restore(d.grime, error) || !sim.baseWear_->restore(d.baseWear, error)) {
        return false;
    }
    if (!sim.landing_->restore(d.landing, error) || !sim.airdrop_->restore(d.airdrops, error)) {
        return false;
    }
    sim.godMode_ = d.godMode;
    sim.devEvents_ = d.devEvents;
    for (const auto& [e, event] : d.devSpawned) {
        if (sim.things_->registry().valid(e)) {
            sim.things_->registry().emplace_or_replace<DevSpawned>(e, DevSpawned{event});
        }
    }
    sim.markDevPeople();
    sim.dev_ = d.dev;
    for (const TravelPoint& p : d.fastTravel.points) {
        if (p.tile >= 0 && (sim.world_ == nullptr || p.tile >= sim.world_->tileCount())) {
            error = "the save has a fast travel point off the world";
            return false;
        }
    }
    for (const int tile : d.fastTravel.way.tiles) {
        if (sim.world_ == nullptr || tile < 0 || tile >= sim.world_->tileCount()) {
            error = "the save has a way home from off the world";
            return false;
        }
    }
    sim.fastTravel_ = std::move(d.fastTravel);
    if (sim.economy_ && !sim.economy_->restore(std::move(d.economy), error)) {
        return false;
    }
    for (const Gathering& g : d.gatherings.book) {
        const GatherKind* kind = sim.gatherings_->kindOf(g.kind);
        if (kind == nullptr || g.act >= static_cast<int>(kind->acts.size())) {
            d.gatherings.book.clear();  // the data no longer has it: it is off, and nothing else is lost
            break;
        }
    }
    sim.gatherings_->state() = std::move(d.gatherings);
    sim.shareDevOptions();
    {
        entt::registry& godReg = sim.things_->registry();
        std::erase_if(sim.godMode_.gifts, [&](Entity gift) { return !godReg.valid(gift); });
        for (const Entity gift : sim.godMode_.gifts) {
            godReg.emplace_or_replace<GodGift>(gift);
        }
    }
    sim.facilities_->restoreMechOrder(d.mechOrder);
    sim.riding_->restore(d.riding);
    sim.nests_->restore(d.nests);
    sim.customs_->restore(d.customs);
    sim.caller_->restore(d.caller);
    if (!sim.aircraft_->restore(d.aircraft, error)) {
        return false;
    }
    // After the machines and the entities it names.
    if (!sim.mountCalls_->restore(std::move(d.mountCalls), error)) {
        return false;
    }
    sim.aircraft_->setClock(sim.time_.steps - 1);
    sim.workFlights_->restore(d.workFlights);
    if (sim.trains_ && d.trains) {
        sim.trains_->restore(*d.trains);
    }
    sim.flung_->restore(d.flung);
    sim.abilities_->restore(d.abilities);
    sim.frost_->restore(d.frost);
    sim.cyclones_->restore(d.cyclones);
    sim.gravity_->restore(d.gravity);
    sim.time_.held = d.held;
    sim.timeStop_ = d.timeStop;
    if (d.stopped) {
        sim.things_->stopFor(d.freed);
        for (const Entity e : d.loosed) {
            sim.things_->loosen(e);
        }
    }
    sim.things_->setStruck(std::move(d.struck));
    sim.surge_->restore(d.surge);
    sim.roots_->restore(d.roots);
    sim.meteors_->restore(d.meteors);
    sim.waves_->restore(d.waves);
    sim.blizzards_->restore(d.blizzards);
    sim.nova_->restore(d.nova);
    sim.tuneAbilities(d.abilityTuning);
    for (auto& [pawn, s] : sim.abilities_->states()) {
        s.focus = sim.abilities_->rules().focusMost;  // one saved before there was any: full
    }
    for (const auto& f : d.focus) {
        const auto found = sim.abilities_->states().find(f.pawn);
        if (found != sim.abilities_->states().end()) {
            found->second.focus = std::clamp(f.focus, 0.0f, sim.abilities_->rules().focusMost);
            found->second.used = {f.used.begin(), f.used.end()};
        }
    }
    sim.martial_->restore(std::move(d.martial));
    sim.spares_->friends = d.martialSaved ? d.spareFriends : true;
    sim.spares_->built = d.martialSaved ? d.spareBuilt : d.surge.spareOwn;
    sim.portals_->restore(std::move(d.portals));  // before the spells, which show the dark of both to the eyes
    sim.spells_->restore(d.spells);
    sim.dread_->restore(d.dread);
    sim.rifts_->restore(d.rifts);
    if (!sim.wires_->restore(d.wires, error)) {
        return false;
    }
    if (!sim.roads_->restore(d.roads, error)) {
        return false;
    }
    sim.health_->restoreSevered(d.severed);
    if (!sim.areas_->restore(d.areas, error)) {
        return false;
    }
    if (!sim.departments_->restore(d.departments, error)) {
        return false;
    }
    StockSaved stock;
    stock.nextId = d.nextStockOrder;
    for (const SaveData::SavedStockOrder& s : d.stockOrders) {
        StockOrder o = s.order;
        o.item = sim.defs_->idOf("Things", s.item);
        o.about = s.about.empty() ? DefId{} : sim.defs_->idOf("Things", s.about);
        for (size_t i = 0; i < s.benches.size(); ++i) {
            o.bills.emplace_back(s.benches[i], s.bills[i]);
        }
        if (o.item.valid()) {  // an item the game no longer has: the order goes
            stock.orders.push_back(std::move(o));
        }
    }
    if (!sim.stock_->restore(stock, error)) {
        return false;
    }
    if (!sim.rooms_->restoreThinRoofs(d.roofs.thin)) {
        error = "the save has a roof outside the map";
        return false;
    }
    if (!sim.rooms_->restoreRoofMarks(d.roofMarks)) {
        error = "the save has a roof area off the map";
        return false;
    }
    sim.rooms_->update();
    // Finding the rooms marks closed ones for a roof, some of them (wide gaps between rocks) only when a wall changes: back to
    // the saved marks, so that a loaded game has the same work as the one that was saved.
    if (!sim.rooms_->restoreRoofMarks(d.roofMarks)) {
        error = "the save has a roof area off the map";
        return false;
    }
    // Finding the rooms plans their floors anew, which the saved game had yet to do (it does when a wall changes, and
    // furniture put in since may have levelled its own spot): put the saved bases and digging back.
    if (!sim.map_.restoreLevelState(d.levelled) || !sim.map_.restoreEarthState(d.earth)) {
        error = "the save has levelled ground off the map";
        return false;
    }
    sim.jobs_->earthLoaded();
    for (const auto& [e, watts] : d.powerWatts) {
        PowerPart* part = sim.things_->registry().valid(e) ? sim.things_->registry().try_get<PowerPart>(e) : nullptr;
        if (part == nullptr || !std::isfinite(watts)) {
            error = "the save has power in a thing that uses none";
            return false;
        }
        part->watts = watts;
    }
    sim.power_->markDirty();
    sim.power_->update();
    sim.roomStats_->refresh();
    sim.temperature_->setOutdoor(sim.outdoorTemperature());
    sim.temperature_->restoreThermostats(d.thermostats);
    sim.temperature_->restore(d.roomTemperatures);
    sim.spoilage_->restore(d.spoilageState);
    {
        DeepResourcesSaved deep;
        for (size_t i = 0; i < d.deep.cells.size(); ++i) {
            if (d.deep.defIndex[i] >= d.deep.defs.size() || d.deep.units[i] > 65535) {
                error = "the save has deep resources that don't fit";
                return false;
            }
            deep.cells.push_back(DeepCell{static_cast<int>(d.deep.cells[i]),
                                          sim.defs_->idOf("Things", d.deep.defs[d.deep.defIndex[i]]),
                                          static_cast<uint16_t>(d.deep.units[i])});
        }
        for (size_t i = 0; i < d.deep.work.size(); ++i) {
            DeepWork w{d.deep.workAt[i], d.deep.work[i], DefId{}};
            if (i < d.deep.tune.size() && !d.deep.tune[i].empty()) {
                w.tune = sim.defs_->idOf("Things", d.deep.tune[i]);
            }
            deep.work.push_back(w);
        }
        deep.rngState = d.deep.rngState;
        deep.rngIncrement = d.deep.rngIncrement;
        deep.found = d.deep.found;
        deep.portions = d.deep.portions;
        if (d.deep.cells.empty() && d.deep.rngState == 0) {
            // An older save without the section: a fresh layer, with the stream the map started with.
        } else if (!sim.deepResources_->restore(deep)) {
            error = "the save has deep resources outside the map";
            return false;
        }
    }
    if (!sim.roofCollapse_->restore(d.roofs)) {
        error = "the save has a fallen roof outside the map";
        return false;
    }
    sim.pitchedRoofs_->restore(d.pitchedRoofs);
    if (!sim.glassHouses_->restoreStyles(d.glassStyles)) {
        error = "the save file's glass house roof shapes are off the map";
        return false;
    }
    sim.crafting_->restore(d.craftingState);
    sim.repair_->restoreMods();
    if (!sim.fire_->restore(d.fire, error)) {
        return false;
    }
    if (!sim.gas_->restore(d.gas, error)) {
        return false;
    }
    sim.swimPools_->refresh();  // the holes first, then the water in them
    if (!sim.flood_->restore(d.flood, error)) {
        return false;
    }
    if (!sim.oil_->restore(d.oil, error)) {
        return false;
    }
    if (!sim.fishing_->restore(d.fishing, error) || !sim.boats_->restore(d.boats, error)) {
        return false;
    }
    if (!d.oilSaved) {
        sim.placeOilField();  // a game from before there was oil: its tile's field comes up where there is room
    }
    sim.refreshTerrainDress();  // catch up with restored mining and earthworks
    if (sim.procgen_) {
        sim.procgen_->dress().refreshAll(sim.map_, *sim.plants_, *sim.floors_);
    }
    sim.lights_->update();  // derived from the buildings and roofs, so not saved: the first step must already see it
    sim.gatherBelts();
    sim.wires_->afterLoad();  // the power is known by now: which torn ends are live, and where people keep clear of them
    sim.captives_->look(sim.time_.steps);  // who is in irons, for a picture drawn before the first step
    sim.refreshAllies();  // not saved: without it allies who came in the first second were taken for raiders
    sim.pathfinder_.redoSearch();  // last: mined rock, roads and fires are all part of what a path pays for
    sim.events_.clear();
    return true;
}

bool moveOffMapThings(Sim& from, const std::vector<Entity>& roots, Sim& to, const std::vector<Entity>& into, bool keepPawns,
                      std::vector<Entity>& made, std::string& error) {
    return SimSaveAccess::moveThings(from, roots, to, into, keepPawns, made, error);
}

std::vector<uint8_t> saveSim(const Sim& sim) {
    SaveData data = SimSaveAccess::collect(sim);
    return saveEncode(data);
}

SaveLoadResult loadSim(const std::vector<uint8_t>& bytes, std::shared_ptr<const DefDatabase> defs, const LandPlace& place) {
    SaveLoadResult result;
    SaveData data;
    if (!saveDecode(bytes, data, result.error)) {
        return result;
    }
    const SimSettings& s = data.settings;
    if (s.mapSize <= 0 || s.mapSize > 4096 || s.pawns < 0 || s.items < 0 || s.checkpointEvery < 0 || s.pathBudget <= 0 ||
        data.seconds < 0 || !worldSettingsValid(data.world)) {
        result.error = "the save file has impossible settings";
        return result;
    }
    const uint64_t defsHash = defs ? defs->contentHash() : DefDatabase().contentHash();
    if (data.defsHash != defsHash) {
        result.warnings.push_back("the data files differ from the ones this save was made with");
    }
    if (data.simVersion != kSimVersion) {
        result.warnings.push_back("this save was made by sim " + data.simVersion + ", this is " + kSimVersion);
    }

    if (data.world.joined && data.world.visit) {
        if (place.land == nullptr) {
            result.error = "the map of a joined tile only loads with the colony it belongs to";
            return result;
        }
        data.settings.land = place.land;
        data.settings.landX = place.x;
        data.settings.landY = place.y;
        data.settings.landZ = place.z;
    }
    std::unique_ptr<Sim> sim = SimSaveAccess::makeEmpty(data, std::move(defs), result.error);
    if (!sim || !SimSaveAccess::restore(*sim, data, result.error)) {
        return result;
    }
    result.sim = std::move(sim);
    return result;
}

std::string saveToJson(const Sim& sim) {
    SaveData data = SimSaveAccess::collect(sim);
    return saveJsonText(data);
}

bool saveFileToJson(const std::vector<uint8_t>& bytes, std::string& json, std::string& error) {
    SaveData data;
    if (!saveDecode(bytes, data, error)) {
        return false;
    }
    json = saveJsonText(data);
    return true;
}

bool readSaveFile(const std::string& path, std::vector<uint8_t>& out, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = path + ": cannot read file";
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool writeSaveFile(const std::string& path, const std::vector<uint8_t>& bytes, std::string& error) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) {
        error = path + ": cannot write file";
        return false;
    }
    return true;
}

}  // namespace colony
