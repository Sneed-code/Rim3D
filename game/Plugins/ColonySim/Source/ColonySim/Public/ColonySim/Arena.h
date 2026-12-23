// The big city's arena (docs/design/arena.md): a few fighters live at the pit, and two of them at a time fight a real bout
// on the sand by the melee rules: rounds, points for blows that land, odds from their records and from how they stand now.
// Unreal's big screens show the snapshot's ArenaView. A bout is stopped before it kills; the ring doctor patches both up.
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class FighterSystem;
class HealthSystem;
class Map;
class MeleeSystem;
class StateHasher;
class Things;
class TradeSystem;
struct GameTime;

// The numbers (ArenaRules in data/defs/Rules). All ours. Times are in steps: 30 to a real second.
struct COLONY_API ArenaRules {
    struct Kind {
        std::string kind;    // PawnKinds: gear and weapon
        std::string from;    // Factions: whose colours and sign the screens show
        std::string called;  // the name the crowd shouts
    };
    bool present = false;
    std::vector<Kind> fighters;  // who lives at the pit; the bouts go round among them
    int rounds = 5;
    int roundSteps = 3600;
    int breakSteps = 600;
    int restSteps = 2700;     // between two bouts: bets are taken for the next
    int walkSteps = 2400;     // the longest the walk to the middle may take
    int resultSteps = 900;
    int hitPoints = 1;        // a blow that lands
    int heavyPoints = 3;      // ...with the head or more than `heavyDamage`
    float heavyDamage = 9.0f;
    float stopLife = 0.4f;    // a fighter this low is beaten
    float stopBlood = 0.3f;   // ...or with this much blood lost
    float houseShare = 0.08f; // what the bet office keeps of every odds
    static ArenaRules read(const DefDatabase& defs);
};

// Where they stand (CityGround.h): the pit's middle and the waiting places along its wall, one per fighter.
struct ArenaSpots {
    CellPos centre{-1, -1, 0};
    std::vector<CellPos> waiting;
    bool present() const { return centre.x >= 0 && waiting.size() >= 2; }
};

enum class ArenaPhase : uint8_t { Rest, Walk, Round, Break, Result };
COLONY_API const char* arenaPhaseName(ArenaPhase phase);

// Every field is saved (section "arena").
struct ArenaFighter {
    Entity pawn = kNoEntity;
    int kind = 0;  // in ArenaRules.fighters
    int won = 0;
    int lost = 0;
};

struct ArenaState {
    uint32_t visit = 0;  // the visit its fighters belong to (Trade.h); 0 before it opened
    std::vector<ArenaFighter> stable;
    int bout = 0;        // counts up; who meets whom follows from it
    int red = 0;         // the two of this bout (or the next, while resting), in `stable`
    int blue = 1;
    ArenaPhase phase = ArenaPhase::Rest;
    int64_t phaseAt = 0;  // the step the phase began
    int round = 0;        // 1 from the first round on
    int points[2] = {0, 0};
    int winner = -1;      // 0 red, 1 blue, 2 a draw; -1 while open
    std::string how;      // "KNOCKDOWN", "STOPPED", "ON POINTS"
    std::vector<std::string> lines;  // the last few things that happened, the newest last
};

// What a screen shows of one fighter.
struct ArenaFighterView {
    Entity pawn = kNoEntity;
    std::string name;
    std::string called;
    std::string from;     // Factions defName
    std::string fromLabel;
    int won = 0;
    int lost = 0;
    int points = 0;
    float life = 1.0f;    // 0 beaten to 1 whole: the worse of head and trunk
    float blood = 0.0f;   // share lost
    float odds = 1.0f;    // what a bet of 1 pays
};

struct ArenaView {
    bool open = false;
    float x = 0.0f;       // the pit's middle, map metres
    float y = 0.0f;
    uint8_t phase = 0;    // ArenaPhase
    int bout = 0;
    int round = 0;
    int rounds = 0;
    int secondsLeft = 0;  // real seconds of this phase
    int winner = -1;
    std::string how;
    ArenaFighterView fighters[2];
    std::vector<std::string> lines;
    std::string next;     // "A / B": who meets after this
};

class COLONY_API ArenaSystem {
public:
    ArenaSystem(Things& things, const Map& map, TradeSystem& trade, FighterSystem& fighters, HealthSystem& health, MeleeSystem& melee, const DefDatabase& defs,
                const GameTime& time);

    const ArenaRules& rules() const { return rules_; }
    const ArenaState& state() const { return state_; }
    // Whether these two are the ones who fight now: their blows are pulled before they kill.
    bool bout(Entity a, Entity b) const;
    void setSpots(ArenaSpots spots) { spots_ = std::move(spots); }  // not saved: the city's ground gives them again
    // One step. `events` since `firstEvent` are this step's: the blows that landed.
    void step(const std::vector<Event>& events, size_t firstEvent);
    void view(ArenaView& out) const;
    bool restore(ArenaState state, std::string& error);
    void hashState(StateHasher& h) const;

private:
    bool open();
    void enter(ArenaPhase phase);
    void pairUp();
    void finish(int winner, const char* how);
    void send(Entity pawn, CellPos goal);
    void say(std::string line);
    bool usable(Entity pawn) const;
    float life(Entity pawn) const;
    float strength(const ArenaFighter& f) const;
    const ArenaFighter& corner(int side) const { return state_.stable[static_cast<size_t>(side == 0 ? state_.red : state_.blue)]; }
    std::string shout(const ArenaFighter& f) const;

    Things& things_;
    const Map& map_;
    TradeSystem& trade_;
    FighterSystem& fighters_;
    HealthSystem& health_;
    MeleeSystem& melee_;
    const DefDatabase& defs_;
    const GameTime& time_;
    ArenaRules rules_;
    ArenaSpots spots_;
    ArenaState state_;
    std::string error_;  // why it can't open: asked once
};

}  // namespace colony
