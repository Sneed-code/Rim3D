#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Sim;
class StateHasher;
struct TradeLine;

// What each faction believes and how it lives (sneed 2026-12-23, docs/design/customs.md). Everything they are is data, one
// Customs def per Factions def of the same name: what a gift is worth to them, what their caravans bring, what their guests
// say about the colony, how they want their dead treated, what they wear and which days they keep. Nothing here draws from
// the game's shared random numbers.

struct CustomTaste {
    std::vector<std::string> what;  // Things defNames or trade words
    float factor = 1.0f;            // times market value as a gift; below 0 an insult
    std::string say;
};

struct CustomMind {
    std::string see;  // Slaves, Prisoners, Machines, Bodies, Filth, Crops or Things
    float rep = 0.0f;
    std::string say;
    std::vector<std::string> things;
    int count = 1;
};

struct CustomWear {
    std::string thing;
    float chance = 1.0f;
    std::string stuff;
};

struct CustomHoliday {
    std::string name;
    int day = 0;  // of the year, 0 to 59
    std::string text;
    float giftFactor = 1.0f;
    float raids = 1.0f;  // how likely they are picked for a raid that day; 0 never
    std::vector<CustomWear> dress;
};

enum class DeadWay : uint8_t { None, Grave, Fire, Leave };

struct FactionCustoms {
    std::string faction;
    std::string creed;
    std::vector<std::string> habits;
    std::vector<CustomTaste> tastes;
    std::vector<std::pair<std::string, int>> brings;
    std::vector<CustomMind> minds;
    std::vector<CustomWear> dress;
    std::vector<CustomHoliday> holidays;
    DeadWay deadWay = DeadWay::None;
    float deadRep = 0.0f;
    std::string deadText;
    bool deadAlone = false;                // not in a grave with others
    std::vector<std::string> deadThings;   // only these burial places will do
};

COLONY_API FactionCustoms readCustoms(const Def& def);
// How `customs` value a thing given to them: the first taste that names it or one of its trade words, null for none.
COLONY_API const CustomTaste* customTaste(const FactionCustoms& customs, const std::string& thing, const std::vector<std::string>& words);
// The holiday kept on this day of the year, null for none.
COLONY_API const CustomHoliday* customHoliday(const FactionCustoms& customs, int dayOfYear);

// ---- Saved (section "customs") ----
struct CustomRemark {   // said by guests; not said again for a while
    std::string faction;
    int mind = 0;       // index in the def's `minds`
    int64_t at = 0;     // game second
};
struct CustomDead {     // a guest who died here and is not yet dealt with
    Entity body = kNoEntity;
    std::string faction;
    std::string name;
    int64_t at = 0;
};
struct CustomsState {
    std::vector<CustomRemark> said;
    std::vector<CustomDead> dead;
    std::vector<uint32_t> looked;  // visits that have had their look round
    int64_t day = -1;              // the last day whose holidays were told
};

class COLONY_API CustomsSystem {
public:
    explicit CustomsSystem(Sim& sim);

    const FactionCustoms* of(const std::string& faction) const;
    // What a gift of `each` market value apiece counts for: taste and holiday. `say` is what they say about it, if anything.
    double giftWorth(const std::string& faction, const Def& thing, const std::vector<std::string>& words, double value, std::string* say = nullptr) const;
    // They were given something: a letter with what they said.
    void given(const std::string& faction, const std::string& say) const;
    // A caravan's own goods on top of its trader's.
    const std::vector<std::pair<std::string, int>>* brings(const std::string& faction) const;
    // Clothes on top of its kind's, from the pawn's own seed.
    void dress(Entity pawn, const std::string& faction, uint64_t seed) const;
    // How likely a raid of theirs is today, times the usual.
    float raidsToday(const std::string& faction) const;

    void step();
    void guestDied(Entity pawn, const std::string& faction);
    void buried(Entity building, Entity body);
    void forget(Entity thing);

    const CustomsState& state() const { return state_; }
    void restore(CustomsState state) { state_ = std::move(state); }
    void hashState(StateHasher& h) const;

private:
    void lookRound();
    bool sees(const CustomMind& mind, CellPos from) const;
    void deadLeft();
    void holidays();
    void put(Entity pawn, const std::vector<CustomWear>& wear, uint64_t seed) const;
    void letter(const char* def, const std::string& text, CellPos cell) const;
    std::string labelOf(const std::string& faction) const;

    Sim& sim_;
    std::vector<FactionCustoms> all_;
    CustomsState state_;
};

}  // namespace colony
