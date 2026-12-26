#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/ThreatMap.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class FighterSystem;
class HealthSystem;
class Map;
class StateHasher;
class Things;
struct GameTime;

// The RTS command layer (sneed 2026-12-21, docs/design/squads.md): with it on, the player (or a test or battle scene)
// puts any number of fighters of one side into a squad and gives the squad a general goal: march somewhere, attack-move
// there, hold an area or guard a pawn or building. The squad keeps a formation (no 25-pawn limit), moves at one pace so
// it arrives together, and decides as a whole when it is beaten. It never fights for its members: each one is still an
// ordinary fighter (Fighters.h) that takes cover, picks targets, helps friends and falls back hurt. The squad only sets
// where each one belongs (its anchor), how far it may stray from there (its leash), whether it presses on (advances) and
// whether it falls back (retreat). Off, nothing here runs and every fighter is as before.
//
// Unreal uses only this header's enums: it reads `rtsOn`, `commandSquads`, `controlGroups` and ThingView::commandSquad
// from the snapshot and sends SquadCommand.

// What a squad is told to do.
enum class SquadGoal : uint8_t {
    None,        // just together: every member holds where it stands
    Move,        // march to the cell in formation; members shoot back from where they are but don't stop to fight
    AttackMove,  // march to the cell; on meeting enemies the squad stops and fights, then goes on once they are gone
    Hold,        // hold an area: members spread over it in formation and fight from inside it
    Guard,       // stay round a pawn or building (and follow a pawn that moves) and fight off whoever comes at it
    FallBack,    // go back to where the last order was given (or a cell) and hold there
};
inline constexpr int kSquadGoalCount = 6;

// How its members stand relative to each other.
enum class Formation : uint8_t { Loose, Line, Column, Wedge, Box };
inline constexpr int kFormationCount = 5;

// How the squad feels about its fight (its morale). Attackers that are beaten take cover first (Pinned) and fall back
// only when it gets worse; defenders that are beaten fall back to a second line.
enum class SquadMood : uint8_t { Steady, Pinned, FallingBack };

struct CommandSquad {
    uint32_t id = 0;
    FactionId side = 0;
    std::vector<Entity> members;  // in slot order: member i stands at slot i of the formation
    int started = 0;              // able members when the order was given (losses count from here)
    SquadGoal goal = SquadGoal::None;
    Formation formation = Formation::Loose;
    float spacing = 0.0f;         // metres between members; 0 for SquadRules spacing
    CellPos target;               // Move / AttackMove / FallBack: where to; Hold: the area's middle
    float radius = 0.0f;          // Hold: the area's radius in metres
    Entity guard = kNoEntity;     // Guard: the pawn or building
    float faceX = 0.0f;           // the way the formation faces (unit vector)
    float faceY = 1.0f;
    float centreX = 0.0f;         // the formation's middle now: it moves toward `target` at the squad's pace
    float centreY = 0.0f;
    int level = 0;
    float rallyX = 0.0f;          // where its members stood when the order was given: attackers fall back here
    float rallyY = 0.0f;
    SquadMood mood = SquadMood::Steady;
    int64_t moodSince = 0;        // game second
    bool engaged = false;         // some member knows an able enemy, seen lately
    int64_t lastContact = 0;      // game second it last was
    int enemies = 0;              // able enemies its members know of, at the last think
    int able = 0;                 // members on their feet, at the last think
    int64_t nextThink = 0;
    std::vector<CellPos> slots;   // where each member belongs now (by member)
    uint32_t army = 0;            // the army it is a group of (Commander.h), 0 for the player's own or a scene's
    float against = 0.0f;         // in an army: the enemies its commander counts against it
};

// Everything the layer keeps between steps; saved as a whole (Save.cpp section "squads").
struct SquadLayerState {
    bool enabled = false;
    uint32_t nextId = 1;
    std::vector<CommandSquad> squads;  // in id order
    // Control groups 1 to 9 (index 0 unused): the pawns the player bound to each number key.
    std::array<std::vector<Entity>, 10> groups;
};

// The numbers (SquadRules in data/defs/Rules/SquadRules.json; all ours: RimWorld has no squads).
struct SquadRules {
    bool startOn = false;          // a new game starts with the layer on
    int thinkEvery = 15;           // game seconds between a squad's looks at itself (half a real second at 1x)
    // Formations.
    float spacing = 2.0f;          // metres between members side by side
    float rowGap = 2.0f;           // metres between rows
    int lineWidth = 12;            // a Line is at most this many wide; more make more rows
    int columnWidth = 2;           // a Column is this many wide
    float looseFactor = 1.6f;      // a Loose blob spaces members this much further than `spacing`...
    float looseJitter = 0.6f;      // ...and shifts each by up to this share of the spacing (fixed per pawn)
    int slotSearch = 4;            // a slot on a wall or a friend's cell moves to a free cell this many cells away at most
    // Moving together.
    float pace = 3.0f;             // metres a second the formation's middle moves at
    float regroupLag = 6.0f;       // ...but it waits while its members are on average this far behind their places
    bool moveTogether = true;      // false: every member walks straight to its place at the end
    float slotFollow = 2.0f;       // a member re-walks to its place only when it moved this far
    // How far a member may stray from its place while it fights (its leash; 0 is no limit).
    float moveLeash = 3.0f;        // marching (Move)
    float attackLeash = 0.0f;      // attack-moving: no leash (sneed: no 10 m leash under a squad goal)
    float holdRadius = 12.0f;      // a Hold area's radius when the order gives none
    float holdMinLeash = 4.0f;     // a member holding at the edge of its area still has this much room
    float guardRing = 4.0f;        // metres from the guarded thing the members stand
    float guardLeash = 15.0f;      // and how far from there they go after an enemy
    float guardFollow = 2.0f;      // a guarded pawn that moved this far gets new places round it
    float fallBackLeash = 3.0f;    // falling back: close to the place it falls back to
    // Morale (sneed: "defenders retreat, attackers take cover"; nobody fights to the last like an RTS unit).
    bool morale = true;            // false: squads never decide to take cover or fall back (members still do, one by one)
    float contactSeconds = 10.0f;  // an enemy seen this long ago still counts as contact
    float moraleHysteresis = 0.2f; // a margin in favour of the mood it is in
    float pinRatio = 1.5f;         // attackers: this many able enemies known per able member, or...
    float pinLost = 0.25f;         // ...this share of the squad down: stop and take cover (Pinned)
    float breakRatio = 3.0f;       // attackers: this many per member, or...
    float breakLost = 0.5f;        // ...this share down: fall back to where the order was given
    float defendRatio = 2.5f;      // defenders (Hold, Guard): this many per member, or...
    float defendLost = 0.4f;       // ...this share down: fall back to a second line
    float fallBackDistance = 15.0f;  // defenders' second line: this far behind the area, away from the way they face
    float regroupSeconds = 20.0f;  // fallen back and no contact this long: the squad steadies and holds there
    float arrivedRadius = 6.0f;    // members on average this close to their places count as there
};

class COLONY_API SquadSystem {
public:
    SquadSystem(Things& things, Map& map, FighterSystem& fighters, HealthSystem& health, const DefDatabase& defs,
                const GameTime& time);

    const SquadRules& rules() const { return rules_; }
    const SquadLayerState& state() const { return state_; }
    bool enabled() const { return state_.enabled; }

    // Commands (SquadCommand). False with a reason in plain words when they can't be done.
    // Turns the layer on or off. Off, every squad lets its members go (they fight on as drafted or AI fighters).
    void setEnabled(bool on);
    // `pawns` become one squad (out of any squad they were in) with this goal. The player's pawns are drafted. Pawns of
    // another side must be fighters already (a raid's pawns leave their raid). `cell`: Move/AttackMove/FallBack's place,
    // Hold's middle; `facing`: Hold's way to face (toward that cell), else from where the squad stands to `cell`; `radius`:
    // Hold's area (0 for the rules'); `guard`: Guard's pawn or building; `spacing` 0 for the rules'.
    bool order(const std::vector<Entity>& pawns, SquadGoal goal, CellPos cell, bool hasFacing, CellPos facing, float radius,
               Entity guard, Formation formation, float spacing, std::string& error, uint32_t army = 0);
    // For the commander above the squads (Commander.h), whose orders name its `army`: they work with the layer off and
    // leave raiders in their raid. releaseArmy lets go of all its squads (or hands them over as they are: `keep`); aim
    // gives a squad a new place to go to or hold without stopping anyone; setRally is where it falls back to if it
    // breaks; setAgainst how many enemies count against it.
    void releaseArmy(uint32_t army, bool keep);
    void aim(uint32_t id, CellPos cell);
    void setRally(uint32_t id, float x, float y);
    void setAgainst(uint32_t id, float enemies);
    // `pawn` can take orders: an able fighter on the map; `side` is its side. The player's own are drafted by asking.
    bool canCommand(Entity pawn, FactionId& side, std::string& error);
    // The squads of `pawns` take a new formation (and spacing, 0 keeping the rules').
    bool setFormation(const std::vector<Entity>& pawns, Formation formation, float spacing, std::string& error);
    // `pawns` leave their squads (a squad left with nobody is gone).
    void disband(const std::vector<Entity>& pawns);
    // Binds control group `group` (1 to 9) to `pawns` (empty clears it).
    bool setGroup(int group, const std::vector<Entity>& pawns, std::string& error);
    // A pawn the player orders on its own (MoveOrderCommand) leaves its squad.
    void release(Entity pawn);

    // The squad `pawn` is in, 0 for none.
    uint32_t squadOf(Entity pawn) const;
    const CommandSquad* find(uint32_t id) const;

    // Every squad looks at itself when due and sets its members' fighter fields. Before the fighters' step.
    void step();
    // At the end of every step: whoever is gone from the world is out of its squad, so a game saved now loads.
    void dropGone();

    // Formation offsets (metres; x to the right, y forward) for `count` members. Public for tests.
    static void offsets(const SquadRules& rules, Formation formation, float spacing, int count, std::vector<float>& xy);

    // After loading a save (Save.cpp).
    bool restore(SquadLayerState state, std::string& error);
    void hashState(StateHasher& h) const;

    // Counters for tests and simrun.
    uint64_t thinks() const { return thinks_; }

private:
    CommandSquad* findMutable(uint32_t id);
    void think(CommandSquad& squad);
    void layOut(CommandSquad& squad);
    void apply(CommandSquad& squad);
    void letGo(Entity pawn);
    void removeFromSquads(Entity pawn);
    void dropEmpty();
    int64_t now() const;

    Things& things_;
    Map& map_;
    FighterSystem& fighters_;
    HealthSystem& health_;
    const GameTime& time_;
    SquadRules rules_;
    SquadLayerState state_;
    uint64_t thinks_ = 0;
    std::vector<float> scratch_;
};

}  // namespace colony
