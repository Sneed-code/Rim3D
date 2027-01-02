#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Errands.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Sim;
class StateHasher;
struct Event;
struct SitePlan;
struct PlanArea;

// Places to explore (docs/design/explore-sites.md): crashed ships, bunkers, temples and hidden labs, made from a seed
// (SiteGen.h), each with loot, traps, guards and things to read. A big home map has one, some world tiles have one, and
// a quest can ask for one (Sim::askSite) and hide things in its deepest room.
//
// The building stands from the start; its loot and its guards are made when somebody of the player's comes near, and the
// guards go again (with their hurts forgotten) when everybody has left and none of them is alarmed, so a place nobody
// visits costs nothing and adds nothing to the colony's wealth.
//
// Unreal reads `sites` from the snapshot and the SiteEntered, SiteClueRead, SiteItemTaken and SiteCleared events; what a
// record says also comes as a Letter.

// Marks a thing of a site that hasn't been taken yet: it isn't the colony's, so it is no part of its wealth. Goes when
// the thing is moved. Saved and hashed.
struct SiteStock {
    CellPos at;
};

// Marks a guard of a site: while it stands at its post unaware it is no danger to the colony (no alarm, no hindrance to
// travel). Saved and hashed.
struct SitePost {};

// What a quest asks for (Sim::askSite).
struct SiteAsk {
    struct Item {
        std::string id;     // the quest's own name for it
        std::string thing;  // a Things def
        int count = 1;
    };
    struct Clue {
        std::string id;
        std::string title;
        std::string text;
        bool extra = false;  // not needed by the quest: it lies wherever there is room for it
    };
    struct Use {
        std::string id;     // the quest's own name for it
        std::string thing;  // a Things def with `use`: a building somebody walks up to and uses, once
        std::string room;   // the role of the room it stands in (the kind's `roles`)
    };
    std::string key;    // unique; asking again with a key already used changes nothing and succeeds
    std::string kind;   // a SiteKinds def: CrashedShip, Bunker, Temple, HiddenLab; empty: any
    int tile = -1;      // the world tile; the colony's own for the home map; -1: chosen between the hops below
    int minHops = 2;
    int maxHops = 4;
    float points = 0.0f;       // the guards' threat points; 0: from the colony's threat when somebody comes near
    std::string guards;        // Remnant, Pirate, Chitinid, None or another faction with people in SiteRules; empty: the kind's choice
    std::vector<Item> items;   // in the deepest room
    std::vector<Clue> clues;   // from the entrance inwards, the last in the deepest room
    std::vector<Use> uses;
    std::vector<GuestInfo> captives;  // people held in the deepest room, set free by walking up to them once it is clear
    std::string captiveSide;   // whose people they are (Factions); empty for nobody's
    std::string leader;        // what the first of its guards is called, when they are people
    bool bare = false;         // nothing to take lies about in it
    // On the home map: how far from the map's middle. Where nothing fits between them, the farthest place that does.
    float minDistanceM = 130.0f;
    float maxDistanceM = 230.0f;
};

// Where an asked-for site is and what has been done there (Sim::siteByKey).
struct SiteStatus {
    std::string key;
    std::string kind;
    int tile = -1;           // -1 on a game without a world
    bool mapExists = false;  // the site is built; until then only the tile is known
    float x = 0.0f;          // its middle and size on that map
    float y = 0.0f;
    float radiusM = 0.0f;
    bool entered = false;
    bool cleared = false;    // the deepest room was reached and no guard is left standing
    std::vector<std::string> cluesRead;   // the quest's ids
    std::vector<std::string> itemsTaken;
    std::vector<std::string> uses;   // things to use that stand there, and those that have been used
    std::vector<std::string> used;
    bool found = false;      // somebody has been near it
    bool manned = false;     // its guards have been chosen: too late to change who is there
    bool claimed = false;    // the colony's own now
    int captivesFreed = 0;
    int captivesDead = 0;
};

struct SiteGuard {
    std::string kind;       // a PawnKinds def, or the Things def of a machine or insect
    CellPos cell;           // its post
    Entity pawn = kNoEntity;  // while it is on the map
    bool gone = false;      // dead, or it never could be made
    bool boss = false;      // the place's `guardian`: a gate can wait for its end
};

struct SiteLoot {
    std::string table;  // LootTables
    CellPos cell;
};

struct SiteItem {
    std::string id;
    std::string thing;
    int count = 1;
    CellPos cell;
    Entity item = kNoEntity;
    bool taken = false;
};

struct SiteClue {
    std::string id;     // the quest's; empty for the site's own
    std::string title;
    std::string text;
    CellPos cell;
    bool read = false;
};

// A thing of the place that is used once (SiteAsk::Use). It is nobody's to take, and it can't be lost: gone, it stands
// there again.
struct SiteUse {
    std::string id;
    std::string thing;
    CellPos cell;  // the lowest corner of its footprint
    Rot4 rot = Rot4::North;
    Entity entity = kNoEntity;
    bool used = false;
    bool again = false;  // and used the second time, for what its def's `use.again` says
    int64_t usedAt = 0;  // game second; a def with `use.becomes` is swapped for that a little later
};

// A gate of a place that stands on a map of its own (ShipDeck.h): it goes when everything in `keys` has been used anywhere in the
// place, or when its guardian has fallen. Until then nothing breaks it.
struct SiteGate {
    std::string id;
    std::string thing;
    CellPos cell;
    Rot4 rot = Rot4::North;
    std::vector<std::string> keys;
    bool guardian = false;
    bool open = false;
    Entity entity = kNoEntity;
};

struct SiteCaptive {
    GuestInfo who;
    CellPos cell;
    Entity pawn = kNoEntity;  // while on the map and not free
    bool freed = false;
    bool dead = false;
};

struct SiteRoomInfo {
    std::string role;
    CellRect rect;
};

struct Site {
    std::string key;     // empty for one nobody asked for
    std::string kind;    // SiteKinds
    std::string tale;    // SiteTales
    std::string guards;  // whose guards: a faction, or None
    uint64_t seed = 0;
    CellRect rect;       // the plan's sheet on the map
    CellPos entrance;    // the cell outside the way in
    CellPos deep;        // a cell of the deepest room
    float points = 0.0f;
    bool stocked = false;  // its loot has been put out
    bool awake = false;    // somebody is near: its guards are on the map
    bool manned = false;   // its guards have been chosen
    bool entered = false;
    bool reached = false;  // somebody has been in the deepest room
    bool cleared = false;
    std::vector<SiteRoomInfo> rooms;  // the shallowest first
    std::vector<CellPos> posts;
    std::vector<SiteGuard> guardList;
    std::vector<SiteLoot> loot;
    std::vector<SiteItem> items;
    std::vector<SiteClue> clues;
    std::vector<SiteUse> uses;
    std::vector<SiteGate> gates;
    std::string behind;       // the gate its guards wait behind: nobody of them is there before it has opened
    float nearM = 0.0f;       // how near one has to come to a room of it before they are there (0: SiteRules `activateM`, to the whole place)
    std::vector<SiteCaptive> captives;
    std::string captiveSide;
    std::string leader;
    bool claimed = false;     // the colony's own: its walls, beds, shelves and stock are theirs, and nobody guards it
    int64_t returnAt = 0;     // those who held it come to take it back at this game second (0: they don't)
};

struct SitePromise {  // an ask for a map that may not exist yet
    SiteAsk ask;
    int tile = -1;
    bool built = false;
};

// Ground a site changed. The map's terrain is made again from the seed on loading, so these are put back.
struct SiteGround {
    CellPos cell;
    uint8_t terrain = 0;  // Terrain
};

struct SiteState {
    std::vector<SiteGround> ground;    // in the order they were changed
    std::vector<Site> sites;           // on this map
    std::vector<SitePromise> asked;    // the colony's, by any map

    bool empty() const { return sites.empty() && asked.empty(); }
};

class COLONY_API SiteSystem {
public:
    explicit SiteSystem(Sim& sim);

    const std::vector<Site>& sites() const { return state_.sites; }
    // Whether a cell lies in a site or the clear strip round it: map generators keep out.
    bool blocked(int x, int y) const;
    // Whether a cell lies in a site nobody has cleared yet: there may be guards and traps, asleep or not.
    bool unsafe(CellPos cell) const;

    // A site of the map's own: at the start of a big home map, or by chance on a visited tile.
    void placeOwn();
    // Builds what was asked for here; false, with a reason, if nothing fits anywhere.
    bool build(const SiteAsk& ask, uint64_t seed, std::string& error);

    // A place that stands already, on a map made for it (the imperial ship's deck, ShipDeck.h): its guards, loot and clues, nothing built.
    Site& settle(const SitePlan& plan, const SiteAsk& ask, uint64_t seed);
    // Hides a trap of that kind in the floor, known to whoever guards the place.
    void hideTrap(DefId trap, CellPos cell, const std::string& guards);
    // Puts the gates and the things to use of a place just settled where they belong.
    void standFixtures(Site& site);
    // Whether the gate of that name stands open (or there is none).
    bool gateOpen(const std::string& id) const;
    // Somebody has just used a way out to another map (a thing whose `use.passage` says where to): who, and where. Empty when nobody has.
    struct Passage {
        Entity pawn = kNoEntity;
        std::string to;
    };
    Passage takePassage() { return std::exchange(passage_, Passage{}); }
    // What a place is: a SiteKinds def, or for one that is nobody's to generate a PlaceKinds def (ShipDeck.h). Null if there is none.
    static const Def* kindDef(const DefDatabase& defs, const std::string& kind);

    // The colony takes over the cleared place at `cell`: its buildings and stock are the colony's, its traps work for it, it
    // is part of the home area, and whoever held it may come back for it. False, with a reason, if it can't be done.
    bool claim(CellPos cell, std::string& error);
    // Why the place can't be claimed now; empty when it can.
    static std::string whyNotClaim(const Site& site);
    // For a place asked for by a quest: more or fewer guards (times `factor`; 0 for nobody at all). False when its guards have
    // been chosen already. A quest's captives can be called off too.
    static bool changeGuards(Site& site, float factor);
    void dropCaptives(const std::string& key);
    // The thing of a place somebody can use: what doing it is called, and why it can't be done now (empty: it can). False
    // for any other thing. Only the main character's hand does it.
    bool usable(Entity pawn, Entity thing, std::string& label, std::string& error) const;
    // Uses it: the pawn stands before it, SiteThingUsed is sent.
    bool use(Entity pawn, Entity thing, std::string& error);
    // Asked before a quest's thing can be used: why not yet, or nothing. By the place's key and the thing's id. Not saved.
    void setUseGate(std::function<std::string(const std::string&, const std::string&)> gate) { useGate_ = std::move(gate); }
    // Puts something to use into a place that was built before the quest had it.
    void addUse(Site& site, const SiteAsk::Use& use);
    // Off the map with everything it carries, as if it had never been there.
    void putAway(Entity pawn);
    std::vector<Site>& sitesForQuests() { return state_.sites; }

    // One game second. Pushes its events.
    void step();
    const SiteState& state() const { return state_; }
    SiteState& stateForAsks() { return state_; }
    // Before anything stands on the map again: the ground as the sites left it.
    bool restoreGround(const SiteState& state, std::string& error);
    bool restore(SiteState state, std::string& error);
    void hashState(StateHasher& h) const;

private:
    struct Rules;
    struct Ground;

    Sim& sim_;
    SiteState state_;
    std::function<std::string(const std::string&, const std::string&)> useGate_;
    Passage passage_;  // between a command and the end of the same step, so not saved

    Rules rules() const;
    std::string pickKind(uint64_t seed) const;
    bool findGround(const SitePlan& plan, const Ground& ground, uint64_t seed, float minDistance, float maxDistance, int pass, CellPos& at,
                    std::vector<CellPos>& tunnel, const PlanArea* own = nullptr) const;
    void raise(const SitePlan& plan, CellPos at, const std::vector<CellPos>& tunnel, const Def& kind, uint64_t seed);
    void tell(Site& site, const SiteAsk& ask, const SitePlan& plan, CellPos at, uint64_t seed);
    void stock(Site& site);
    void man(Site& site);
    void wake(Site& site);
    void sleep(Site& site);
    Entity makeGuard(const Site& site, const SiteGuard& guard, uint64_t seed);
public:
    // Somebody of that side who belongs to no site, armed and dressed as its guards are: at ease at that cell until they see or hear
    // something, or after the player's people from the first (`atEase` false). kNoEntity when there is no room.
    Entity postGuard(const std::string& faction, const std::string& kind, CellPos cell, uint64_t seed, bool atEase);
private:
    void wakeCaptives(Site& site);
    void watchCaptives(Site& site, bool near);
    void watchItems(Site& site);
    void watchUses(Site& site);
    void standUse(SiteUse& use);
    void watchGates(Site& site);
    void readClues(Site& site);
    void spotTraps(const Site& site);
    void say(const char* what, const Site& site, const std::string& id, CellPos cell);
    void letter(const std::string& text, CellPos cell, int kind);
};

}  // namespace colony
