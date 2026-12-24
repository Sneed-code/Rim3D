#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>

namespace colony {

// A monster that hunts (def `race.hunter`, docs/design/monsters.md "Hunting"): it picks prey that is alone, weak or in
// the dark, comes at it from a side the guns can't see, breaks off when it is being shot to pieces, hides, and comes
// back from somewhere else. Part of the fighter system (FighterHunt.cpp).
enum class HuntPhase : uint8_t {
    Stalk = 0,   // on its way to a place out of sight near its prey
    Strike = 1,  // straight at it
    Away = 2,    // broken off: to a hiding place, and waiting there
};

// On the pawn from its first look at an enemy on. Saved (section "hunters").
struct Hunter {
    HuntPhase phase = HuntPhase::Stalk;
    Entity prey = kNoEntity;
    bool hasLair = false;       // `lair` is set: where it stalks to, or hides
    CellPos lair;
    int64_t until = 0;          // Stalk: strikes by then, there or not (0: not set out yet). Away: comes back then
    int64_t aloneSince = 0;     // the last of the people it came with left or fell then; 0: they are about
    float wholeAtStrike = 1.0f;  // its hit points left when this strike began, as a share
    int breaks = 0;             // times it broke off so far
    float fromX = 0.0f;         // where it last came from: the next strike comes from another side
    float fromY = 0.0f;
};

}  // namespace colony
