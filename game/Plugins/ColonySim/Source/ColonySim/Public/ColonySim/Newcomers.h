#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Def;
class DefDatabase;
class Rng;
class Sim;
class StateHasher;
struct Quest;

// People who walk up and ask to live with the colony (sneed 2027-01-01, docs/design/newcomers.md). Every day that passes adds
// one to a number, up to a cap; on every day the colony is smaller than it, somebody may come: of any race, each with a story
// of their own, to take in or turn away. They are no incidents: they don't use the narrator's clocks.
//
// They are quests of the kind Newcomer, so they are offered, answered and saved like one: `people` who stands there, `faction`
// who is after them (Hunted), `launchAt` and `squad` that attack.

struct NewcomerState {
    int lastDay = 0;  // the day whose chance has been taken
    struct Tale {
        uint32_t quest = 0;
        std::string tale;  // NewcomerTales defName
    };
    std::vector<Tale> tales;         // of the quests still on the list
    std::vector<std::string> told;   // the newest last; those don't come again for a while
    // A harpy who came for a mate. Once she has one, more of them come after `dueAt`.
    struct Seeker {
        Entity pawn = kNoEntity;
        int64_t dueAt = 0;  // 0: nobody yet
    };
    std::vector<Seeker> seekers;
};

class COLONY_API NewcomerSystem {
public:
    static constexpr const char* kQuestType = "Newcomer";

    NewcomerSystem(Sim& sim, uint64_t seed) : sim_(sim), seed_(seed) {}

    void step();

    // ---- The chance ----
    int wanted() const;              // how many people the colony could have by now: the days so far, up to the cap
    int size() const;                // the colony's own people and its slaves, wherever they are
    float chanceToday() const;       // 0 when the colony is large enough
    // Somebody comes now, whatever the chance says: this kind (a Quests def of the kind Newcomer), or any. `id` is 0 for the
    // kinds that need no answer (slavers, a crashed pod).
    bool come(const std::string& kind, uint32_t& id, std::string& error);

    // ---- For QuestSystem ----
    bool offer(Quest& quest, const Def& def, std::string& error);
    bool accept(Quest& quest, const Def& def, std::string& error);
    void turnedAway(const Quest& quest, bool declined);
    void step(Quest& quest, const Def& def);  // one that is under way (Hunted)
    std::string words(const Quest& quest, const std::string& path) const;
    std::string title(const Quest& quest) const;
    std::string race(const Quest& quest) const;   // "Drow"
    std::string voice(const Quest& quest) const;  // the sound of somebody saying it, once there are any (NewcomerTales `voice`)
    bool place(const Quest& quest, float& x, float& y, std::string& label) const;

    // She came for a mate and has none yet.
    bool seeking(Entity pawn) const;
    float seekFactor() const;
    // A race for somebody from anywhere (NewcomerRules `races`, by weight).
    static std::string anyRace(const DefDatabase& defs, Rng& rng);

    NewcomerState& state() { return state_; }
    const NewcomerState& state() const { return state_; }
    void hashState(StateHasher& h) const;

private:
    Sim& sim_;
    uint64_t seed_ = 0;
    NewcomerState state_;

    const Def* rules() const;
    double rule(const char* path, double fallback) const;
    int64_t now() const;
    const Def* tale(const Quest& quest) const;
    std::string host() const;
    bool manHere() const;
    bool canCome(const Def& def) const;
    bool slavers(const Def& def, std::string& error);
    void watchOffers();
    bool stepSeekers();
    const Def* pickTale(const std::string& what, const std::string& race, int room, Rng& rng) const;
    void letter(const Quest& quest, const Def& def, const char* path, int kind) const;
};

}  // namespace colony
