#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class StateHasher;
class Things;
struct Event;

// The protagonist's talent tree (task P3). See docs/design/talents.md.
//
// The protagonist (a Colonist with `protagonist` set) earns XP, for now from quests only; every 100 XP is a level, and a
// level gives a talent point, a trait point (only counted so far) and 2% more hit points. A point is spent on a rank of a
// talent (the Talents defs). A talent changes one or more stats by so much per rank, and the systems that use a stat ask
// `statFactor` (a share) or `statAdded` (an amount, metres say). Some only count at the
// right moment (`when`), and each tree has one move: a talent used with a key (UseTalentMoveCommand).
// A `toggle` is used with a key too, but hangs among the other talents.
// Unreal does not include this header: it reads `Snapshot::talents`.

// A talent that is used, not just had: the def's `move`. Every list holds a value for each rank; the last one goes on for
// higher ranks and an empty list is 0. Times are real seconds at 1x (30 steps).
struct TalentMove {
    std::vector<double> cooldown;     // from one use to the next
    std::vector<double> seconds;      // how long the stats and the barrier hold
    std::vector<std::pair<std::string, std::vector<double>>> stats;  // changes to stat factors meanwhile
    std::vector<double> heal;         // share of every open wound and of the blood lost that is mended at once
    std::vector<double> barrier;      // damage swallowed before any reaches her
    std::vector<double> radius;       // enemies this near (metres) and in sight are thrown off their feet
    std::vector<double> knockSeconds;  // and stay down this long

    // A move that is switched on and off instead (the def's `toggle`; focus): no wait, but it uses up a charge while it is on, which
    // fills again while it is off. `drain` is the share a second and in the player's own seconds: the world, and with it the sim,
    // goes at `worldSpeed` meanwhile. It ends by itself when the charge is gone, when she can't act, and without a gun or bow in hand.
    bool toggle = false;
    double drain = 0.25;
    double refill = 30.0;     // seconds from empty to full
    double worldSpeed = 1.0;  // 0.2: the world is slowed by 80%

    static double at(const std::vector<double>& list, int rank);
};

// When a talent's stat counts: always, a moment after a kill, standing still, or badly hurt (TalentRules).
enum class TalentWhen : uint8_t { Always, Kill, Still, Hurt };

// One talent, from the Talents defs.
struct TalentDef {
    DefId def;
    std::string defName;
    std::string tree;    // which of TalentRules' trees it hangs in ("Cybernetics", "Biology", "Psy", "Engineering")
    // What it changes, e.g. "aimSpread", "damageTaken" (the list is in docs/design/talents.md), and by how much per rank:
    // 0.10 is +10% of the factor (or 0.10 added, for a stat asked for with `statAdded`). The def's `stat` and `perRank`,
    // or its `stats` for several.
    std::vector<std::pair<std::string, double>> stats;
    int maxRank = 1;
    int cost = 1;        // points per rank
    std::vector<std::pair<std::string, int>> needs;  // talent and the rank it needs, sorted by name
    int treeRanks = 0;   // ranks of other talents in the same tree it needs
    TalentWhen when = TalentWhen::Always;
    bool isMove = false;  // `move` (or `toggle`) is used, `stat` is empty
    TalentMove move;
    std::string story;   // a story quest that must be done first ("" for none): she remembers it only then
};

// The numbers from TalentRules (data/defs/Rules). `present` is false without that def.
struct COLONY_API TalentRules {
    // One tree of talents, in the order the screen shows them.
    struct Tree {
        std::string name;
        std::string label;
        std::string description;
    };
    std::vector<Tree> trees;
    bool present = false;
    int64_t xpFirstPoint = 100;     // XP for the first point; the n-th point costs this + growth x (n - 1)
    int64_t xpGrowthPerPoint = 0;
    int maxPoints = 99;             // the top level is one more
    double hpPerLevel = 0.02;       // share of her base hit points every level after the first adds, not compounding
    int traitPointsPerLevel = 1;    // counted and shown, nothing spends them yet
    std::string unlockedBy;         // the story quest that opens the whole page, in a game that has a story; "" for open from the start
    std::string lockedText;         // what the page says until then
    double minFactor = 0.1;         // a stat factor never goes below this
    int killSteps = 180;            // how long `when: kill` holds
    int stillSteps = 30;            // how long she stands still before `when: still` counts
    std::map<std::string, int64_t> jobXp;  // for a finished job, by its name
    int64_t shotXp = 0;
    int64_t meleeHitXp = 0;
    double hurtBelow = 0.5;         // `when: hurt`: her worst body zone is under this share

    static TalentRules read(const TunedDefs& defs);
};

// A move in use or on its way back, in steps left.
struct TalentMoveState {
    int active = 0;
    int cooldown = 0;
    int cooldownFrom = 0;  // what `cooldown` started at
    float spent = 0.0f;    // of a toggle's charge: 0 full, 1 empty. While it is on, `active` is 1
};

// One pawn's talents: the saved state.
struct TalentState {
    int64_t xp = 0;
    int bonusPoints = 0;               // points the story gave, over those her levels earned
    std::map<std::string, int> ranks;  // talent defName -> rank, only ranks above 0
    std::map<std::string, TalentMoveState> moves;  // only those active or cooling down
    float barrier = 0.0f;              // damage the barrier still swallows
    int killLeft = 0;                  // steps `when: kill` still holds
    int stillFor = 0;                  // steps she has stood still, up to stillSteps
    float lastX = 0.0f;                // where she was in the last step
    float lastY = 0.0f;
    bool hurt = false;                 // `when: hurt` counts
};

class COLONY_API TalentSystem {
public:
    TalentSystem(Things& things, const DefDatabase& defs);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    const TalentRules& rules() const { return rules_; }
    const std::vector<TalentDef>& talents() const { return talents_; }
    const TalentDef* find(const std::string& defName) const;

    // A living protagonist: the only pawn that has talents.
    bool eligible(Entity pawn) const;

    const std::map<Entity, TalentState>& states() const { return states_; }
    std::map<Entity, TalentState>& states() { return states_; }
    const TalentState* state(Entity pawn) const;

    // Total XP at which the n-th point is earned (0 for n = 0).
    int64_t xpForPoints(int n) const;
    int pointsEarned(Entity pawn) const;
    int pointsSpent(Entity pawn) const;
    int pointsFree(Entity pawn) const { return pointsEarned(pawn) + bonusPoints(pawn) - pointsSpent(pawn); }
    int bonusPoints(Entity pawn) const;
    int level(Entity pawn) const { return pointsEarned(pawn) + 1; }  // 1 for anyone without XP
    int traitPoints(Entity pawn) const { return pointsEarned(pawn) * rules_.traitPointsPerLevel; }
    // Times her base hit points at her level (1 at level 1).
    double hpFactor(Entity pawn) const { return 1.0 + rules_.hpPerLevel * pointsEarned(pawn); }
    // Puts it on her body (`Health::levelHp`), to be worked out at the next health step unless `mark` is false (a load,
    // which works every body out itself). `step` keeps it up for a body that came from another map.
    void applyLevel(Entity pawn, bool mark = true);
    int rank(Entity pawn, const std::string& talent) const;
    int treeRanks(Entity pawn, const std::string& tree) const;  // ranks bought in one tree, its move left out

    // Says whether a story quest (its defName) is done. The sim's owner of the story sets it; with none set every
    // talent with a `story` stays locked. Not saved: whoever sets it sets it again after a load.
    // `told` says whether this game has a story at all: without one nothing waits for `unlockedBy`.
    void setStoryGate(std::function<bool(const std::string&)> gate, std::function<bool()> told = {}) {
        storyGate_ = std::move(gate);
        storyTold_ = std::move(told);
    }
    // True until the story has opened the talents (TalentRules::unlockedBy): no point can be spent. Points are counted anyway.
    bool shut() const { return !rules_.unlockedBy.empty() && storyTold_ && storyTold_() && !(storyGate_ && storyGate_(rules_.unlockedBy)); }
    // True while a talent waits for its story quest.
    bool storyLocked(const TalentDef& talent) const { return !talent.story.empty() && !(storyGate_ && storyGate_(talent.story)); }

    // ---- Commands ----------------------------------------------------------------------------
    // Adds XP to the protagonist; a TalentPoint event comes for each point it earns. Fails for a pawn
    // that has no talents or an amount that is not positive.
    bool addXp(Entity pawn, int64_t amount, std::vector<Event>& events, std::string& error);
    // Points that come from the story, not from a level. A TalentPoint event comes for each.
    bool addPoints(Entity pawn, int count, std::vector<Event>& events, std::string& error);
    // Spends points on one more rank. Fails for a talent that doesn't exist, is at its top rank,
    // has a requirement missing or costs more than the free points.
    bool spend(Entity pawn, const std::string& talent, std::string& error);

    // Uses a move she has learned: its cooldown and time start, and what happens at once is done by the hook (setMoveHook).
    // Sends TalentMoveUsed. Fails when it isn't learned or a move, isn't back yet, or she can't act.
    bool useMove(Entity pawn, const std::string& talent, std::vector<Event>& events, std::string& error);
    // Switches off a move that is a toggle. False: it isn't on (nothing wrong with that: it may have ended by itself just now).
    bool endMove(Entity pawn, const std::string& talent);
    // The healing and the throwing of a move, done by the sim, which has the systems for it.
    struct MoveEffect {
        float heal = 0.0f;
        float radius = 0.0f;
        int knockSteps = 0;
    };
    void setMoveHook(std::function<void(Entity, const MoveEffect&)> hook) { moveHook_ = std::move(hook); }

    // ---- Working -----------------------------------------------------------------------------
    // One step, at its end: moves run out and come back, and the moments of `when` are worked out.
    void step();
    // She killed an enemy.
    void noteKill(Entity killer);
    // What is left of a hit after the barrier took its share.
    float absorb(Entity pawn, float amount);
    float barrierFull(Entity pawn) const;  // what the barrier in use held at first
    // Gives XP for the jobs that ended "done" among events[from..]. Called once a step.
    void awardJobXp(const std::vector<Event>& events, size_t from, std::vector<Event>& out);
    // What a stat is multiplied by for this pawn: 1 plus the ranks' changes, never below the rules'
    // `minFactor`; exactly 1 for a pawn with no talents.
    double statFactor(Entity pawn, const char* stat) const;
    // The ranks' changes to a stat on their own, for one that is an amount: 0 for a pawn with no talents.
    double statAdded(Entity pawn, const char* stat) const;

    // Drops the states of pawns that no longer exist. Hash of the state, for Sim::stateHash.
    void prune();
    void hashState(StateHasher& h) const;

private:
    Things& things_;
    const DefDatabase& defs_;
    TalentRules rules_;
    std::vector<TalentDef> talents_;
    std::map<Entity, TalentState> states_;
    std::function<bool(const std::string&)> storyGate_;
    std::function<bool()> storyTold_;
    std::function<void(Entity, const MoveEffect&)> moveHook_;

    bool counts(const TalentState& s, TalentWhen when) const;
    bool canAct(Entity pawn) const;
    bool holdsRanged(Entity pawn) const;  // a gun or a bow in the hands
};

}  // namespace colony
