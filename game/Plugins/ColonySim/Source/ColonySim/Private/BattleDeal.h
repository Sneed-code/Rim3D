// The people of one side of a fight, dealt their gear, weapons and races by BattlefieldRules: the battle scene (Battlefield.cpp)
// and the developer menu's fight (DevFights.cpp).
#pragma once

#include "ColonySim/Raids.h"

#include <cstddef>
#include <string>
#include <vector>

namespace colony {

class Def;
class DefDatabase;
class Rng;

struct BattleDealt {
    std::vector<RaidSystem::SkirmishFighter> fighters;
    int races = 0;
    int winged = 0;
    int naked = 0;
    int armoured = 0;
};

// `more`: how many times bigger the side is than the one the rules' numbers are for. `peoples`: Lineages defNames dealt round; none:
// everybody is of the faction's own people. False with `error` when the rules can't be followed.
bool battleDeal(const DefDatabase& defs, const Def& rules, int count, double more, const std::vector<std::string>& peoples, Rng& rng,
                BattleDealt& out, std::string& error);
std::vector<std::string> battlePeoples(const Def& rules);
// One of the rules' gear sets, no weapon; `heavy`: marine, recon or cataphract armour.
RaidSystem::SkirmishFighter battleGearSet(const Def& rules, size_t set, bool& heavy);

}  // namespace colony
