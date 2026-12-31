#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Burials;
class CombatSystem;
class DefDatabase;
class DrugSystem;
class FighterSystem;
class Gas;
class HealthSystem;
class JobSystem;
class Map;
class MoodSystem;
class OilSystem;
class PoolSystem;
class PowerGrid;
class PrisonerSystem;
class QuestSystem;
class Rooms;
class SocialSystem;
class StateHasher;
class Things;
struct GameTime;
struct Recipe;

// Buildings that do something of their own (docs/design/facilities.md): graves, pods people get into, instruments, the
// machine workshop, gene machines, waste, beacons and pumps. A Things def with a `facility` block is one; `facility.kind`
// says which, the block's other fields are its numbers, `facility.effect` is the sentence shown on its panel.
//
// One small record per building (Facility) is all the state. The player's orders come as FacilityCommand; the inspect
// panel asks lines() and actions(), so Unreal needs to know nothing about the kinds.
enum class FacilityKind : uint8_t {
    None,
    Burial,       // graves and the sarcophagus: hold a body
    Cage,         // gibbet cage: shows a stranger's body; terror
    Spike,        // skullspike: terror
    Instrument,   // listeners enjoy the player's music
    DanceLight,   // a dance floor; parties near it are better
    Speaker,      // louder dances and parties near it
    SmokePot,     // burnbong: smokeleaf for whoever sits round it
    SmokeCloud,   // autobong: keeps everyone near it stoned
    SleepBoost,   // sleep accelerator: beds beside it rest faster
    Stasis,       // cryptosleep casket
    Biosculpter,
    Supercharger,
    Gestator,     // grows friendly machines from its bills
    Recharger,
    BandNode,
    Booster,
    Subcore,      // soft and rip scanners: a subcore out of a person
    WasteMaker,   // toxifier generator, infinite chemreactor: gives `makes` every so many days
    Focus,        // altar, ideogram, throne, reliquary: a better place to meditate
    Lectern,
    GeneExtractor,
    GeneBank,
    GeneAssembler,
    AirPump,
    SiteScanner,
    Beacon,
    Vat,          // growth vat: grows machine bodies for the gestators
    Platform,     // holding platform: a chained brood insect, bled for its ichor
    Oil,          // pipes, pump jacks, the refinery, tanks (Oil.h says what the panel shows)
    Pool,         // a dug swimming pool (Pools.h)
    Tools,        // tool cabinet: benches near it work faster
    Soother,      // resonance emanator: everybody near it feels calmer
    Passive,      // does its work through another system (fuel, bills, gas): only a line on the panel
};

struct FacilitySpec {
    FacilityKind kind = FacilityKind::None;
    std::string effect;  // one plain sentence for the panel and the build tip
};

// On every building whose def has a `facility` block.
struct Facility {
    Entity held = kNoEntity;    // the person or body inside (it has no Position; InsideFacility points back)
    Entity wanted = kNoEntity;  // someone who can't walk that a hauler should carry here
    Entity speaker = kNoEntity; // Lectern: who is giving the speech now
    int64_t since = 0;          // game second `held` went in, or the last thing it did
    int64_t readyAt = 0;        // game second it can be used again (lectern), or a speech ends
    double progress = 0.0;      // game seconds of powered work done
    double needed = 0.0;        // and how many the running job takes; 0 when idle
    int64_t unpowered = 0;      // game seconds in a row a running pod had no power
    std::string mode;           // the chosen cycle, gene, relic or body, or the machine being grown (a def name)
    bool autoUse = true;        // the supercharger: colonists use it by themselves; the vat: grows one after another
    std::vector<std::string> genes;  // GeneBank: the Genes defs it stores
};

// On a pawn or body inside a building, or chained on a holding platform (that one stays on the map). Rebuilds nothing: it
// is saved as it is.
struct InsideFacility {
    Entity building = kNoEntity;
    CellPos cell;  // where it comes out if the building is gone
};

// On a dead person lying on the map (not in a grave): since when.
struct LyingDead {
    int64_t since = 0;
};

// On a machine the colony grew.
struct ColonyMech {
    float energy = 1.0f;    // 0 to 1
    bool charging = false;  // on its way to a recharger, or standing at one
    bool dormant = false;   // out of energy: shut down until it has some again
    float waste = 0.0f;     // wastepacks owed by the recharger, not whole yet
};

// Genes a person got from the gene machines, on top of its lineage's.
struct ExtraGenes {
    std::vector<std::string> genes;
};

// Work is what a worker machine does without an order of its own; it is never given or saved.
enum class MechOrder : uint8_t { Guard, Follow, Recharge, Work };
COLONY_API const char* mechOrderName(MechOrder order);

// What a player can do at a building now. `id` is FacilityCommand::action.
struct FacilityAction {
    std::string id;
    std::string label;
    bool needsPawn = false;  // the command names a pawn: one of candidates()
    bool chosen = false;     // a mode that is picked now
    std::string blocked;     // why it can't be done now, in plain words; empty when it can
};

// The systems it works with. Any may be null (tests).
struct FacilityLinks {
    const PowerGrid* power = nullptr;
    Rooms* rooms = nullptr;
    Gas* gas = nullptr;
    const SocialSystem* social = nullptr;
    MoodSystem* mood = nullptr;
    DrugSystem* drugs = nullptr;
    QuestSystem* quests = nullptr;
    PrisonerSystem* prisoners = nullptr;
    FighterSystem* fighters = nullptr;
    CombatSystem* combat = nullptr;
    OilSystem* oil = nullptr;
    PoolSystem* pools = nullptr;
    Burials* burials = nullptr;               // graves in full (Burials.h); without it they only hold a body
    std::vector<Event>* events = nullptr;
    std::function<void(Entity)> remakeGenes;      // works a person's genes out again
    std::function<Entity()> leader;               // whom following machines follow
    // Binders (Binders.h): what they add to the bandwidth, and each machine's own order. Null: none, and the colony's.
    std::function<int()> binderBandwidth;
    std::function<MechOrder(Entity machine, MechOrder colony, Entity leader)> orderFor;
    std::function<void()> orderedAll;             // an order to every machine was given
};

class COLONY_API Facilities {
public:
    Facilities(Things& things, Map& map, HealthSystem& health, JobSystem& jobs, const DefDatabase& defs, const GameTime& time);
    void setLinks(FacilityLinks links) { links_ = std::move(links); }
    void setBinders(std::function<int()> bandwidth, std::function<MechOrder(Entity, MechOrder, Entity)> orderFor,
                    std::function<void()> orderedAll) {
        links_.binderBandwidth = std::move(bandwidth);
        links_.orderFor = std::move(orderFor);
        links_.orderedAll = std::move(orderedAll);
    }

    const FacilitySpec& specOf(DefId def) const;
    FacilityKind kindOf(Entity building) const;

    // Once a step (it keeps to the game clock by itself).
    void step();

    // ---- The panel ------------------------------------------------------------------------------
    std::vector<std::string> lines(Entity building) const;
    std::vector<FacilityAction> actions(Entity building) const;
    std::vector<Entity> candidates(Entity building) const;  // who can be sent to it, by id
    // FacilityCommand. False, with a reason in plain words, when it can't be done.
    bool command(Entity building, const std::string& action, Entity pawn, std::string& error);

    // ---- Bodies ---------------------------------------------------------------------------------
    bool isBody(Entity pawn) const;        // a dead person (not an animal, not a machine)
    bool isColonist(Entity pawn) const;    // a living person of our own side (slaves too), not a prisoner or visitor
    bool strangerBody(Entity pawn) const;  // of another side, or a prisoner
    std::string shortName(Entity pawn) const { return nameOf(pawn); }
    // Where a hauler should take this body or helpless person, or kNoEntity; the nearest free place that fits best.
    // An empty cage waits for a stranger's body. Only one is ever offered (the nearest), however many lie about.
    bool cageWaits() const;
    bool forCage(Entity body) const;
    Entity placeFor(Entity body, Entity hauler, CellPos& stand) const;
    // Whether `building` still takes `who` (a hauler is on the way).
    bool takes(Entity building, Entity who, std::string* why = nullptr) const;
    // Puts someone inside, off the map.
    bool putIn(Entity building, Entity who, std::string& error);
    // Takes them out again, beside the building.
    bool takeOut(Entity building, std::string& error);
    // Whether a body of a friend or partner has lain unburied for more than a day.
    bool friendUnburied(Entity pawn) const;
    // How much slower a slave's suppression falls where it stands: 1 without spikes and cages near.
    float terrorFactor(Entity slave) const;

    // ---- Use by a person ------------------------------------------------------------------------
    // Whether this person may go in or use it now.
    bool canUse(Entity building, Entity pawn, std::string& why) const;
    // It has walked up to the building (the UseFacility job's last step).
    bool arrive(Entity building, Entity pawn, std::string& error);
    // The supercharger a colonist should use by itself now, or kNoEntity.
    Entity superchargerFor(Entity pawn, CellPos& stand) const;

    // ---- Effects other systems ask for ----------------------------------------------------------
    bool recreationAllowed(Entity building, Entity pawn) const;
    float recreationFactor(Entity building, Entity pawn) const;  // times the joy gained there
    void recreated(Entity building, Entity pawn, bool starting);  // a second of recreation there
    float partyFactor(CellPos cell) const;                       // times a party's joy
    float sleepFactor(Entity bed) const;                         // 1.35 beside a running accelerator
    float sleepHunger(Entity bed) const;
    float learningFactor(Entity pawn) const;
    float moveFactor(Entity pawn) const;                         // machines near a booster
    float benchFactor(Entity bench) const;                       // tool cabinets near it: 1.06, two at most 1.12
    bool soothed(Entity pawn) const;                             // near a running emanator, and not deaf to it
    void setSensitivity(std::function<float(Entity)> of) { sensitivity_ = std::move(of); }  // to resonance
    bool inStasis(Entity pawn) const;                            // needs and health stand still
    bool slabSleeper(Entity pawn) const;                         // its own bed is a slab
    std::vector<CellPos> beaconCells() const;                    // cells framed by powered landing beacons

    // ---- The machine workshop -------------------------------------------------------------------
    int bandwidth() const;
    int bandwidthUsed() const;  // machines alive and being grown
    bool canGrow(Entity gestator, const Recipe& recipe, std::string* why = nullptr) const;
    bool grow(Entity gestator, const Recipe& recipe, std::string& error);
    MechOrder mechOrder() const { return order_; }
    bool orderMachines(const std::string& order);  // "guard", "follow" or "recharge", to all of them
    void restoreMechOrder(MechOrder order) { order_ = order; }
    std::vector<Entity> machines() const;  // alive, by id
    Entity makeMachine(DefId def, CellPos cell);  // a friendly machine of the colony
    DefId bodyFor(DefId machine) const;           // the vat-grown body that fits it (MechBodyLight...)
    bool worksAt(Entity machine) const;           // a worker machine (race.worker): it works instead of standing guard
    void letGo(Entity machine);                   // no longer the colony's

    // ---- Shared with Binders
    std::string nameOf(Entity thing) const;
    int stored(DefId item) const;              // on stockpiles and shelves, not reserved
    bool takeStored(DefId item, int count);
    void note(Entity building, Entity who, const std::string& text) const;  // tells the player

    void hashThing(Entity e, StateHasher& h) const;

private:
    bool runs(Entity building) const;
    double num(Entity building, const char* field, double fallback) const;
    std::string labelOf(const std::string& kind, const std::string& defName) const;
    bool isPerson(Entity pawn) const;
    float metres(Entity a, Entity b) const;
    bool holdsPeople(FacilityKind kind) const;
    bool canChain(Entity building, Entity creature, std::string& why) const;
    void chain(Entity platform, Entity creature);
    void unchain(Entity platform, Facility& f);
    void stepPlatform(Entity platform, Facility& f, int64_t now);
    void stepVat(Entity vat, Facility& f, int64_t now);
    double ichorPerDay(Entity platform, Entity creature) const;
    double escapeDays(Entity platform) const;
    int onMap(DefId item) const;
    double unit(Entity e, uint64_t salt) const;
    bool standCell(Entity building, CellPos from, CellPos& out) const;
    bool drop(DefId item, int count, CellPos around) const;
    bool loaderPays(Entity building, bool take, std::string* why);
    bool payNeeds(const std::vector<std::pair<DefId, int>>& needs, std::string* why) const;
    std::vector<std::pair<DefId, int>> cycleCosts(Entity building, const std::string& mode) const;
    void finishCycle(Entity building, Facility& f);
    void sculpt(Entity building, Entity pawn, const std::string& mode);
    std::vector<std::string> spareGenes(Entity pawn) const;
    std::vector<Entity> banksNear(Entity building) const;
    std::vector<std::string> bankedGenes(Entity building) const;
    void stepHeld();
    void stepBuildings(int64_t now);
    void stepMinute(int64_t now);
    void stepHour(int64_t now);
    void stepMachines(int64_t now);
    void music();
    bool startSpeech(Entity lectern, Entity pawn, std::string& error);
    void endSpeech(Entity lectern, Facility& f);
    void setSeverity(Entity pawn, const char* hediff, float severity);
    float severity(Entity pawn, const char* hediff) const;

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    JobSystem& jobs_;
    const DefDatabase& defs_;
    const GameTime& time_;
    FacilityLinks links_;
    std::function<float(Entity)> sensitivity_;
    std::vector<FacilitySpec> specs_;  // per def id
    MechOrder order_ = MechOrder::Guard;
};

}  // namespace colony
