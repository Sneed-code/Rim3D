#pragma once

#include "CoreMinimal.h"

#include "KinArt.h"

// How big the kin's heads are drawn. Apart from KinArt.h on purpose: that file is an input of the art steps makehuman-garments and
// kin-art (over an hour on the PC), and nothing here changes a model.

inline constexpr int32 KinLizardFolk = 4;

/** How far ahead of the head's joint a human's nose is (cm): what a bigger head brings forward with it. */
inline constexpr float KinNoseCm = 15.0f;
/** How big a kin's head is drawn, times its art, women and men alike (sneed 2026-12-26: "the snake lizard heads are kinda small ..
 *  mostly snake"): the skeleton's, so all on the head grows with it (docs/design/kin.md "The head's size"). A kin not named keeps 1. */
inline float KinHeadSize(int32 Kin) { return Kin == KinSerpentrix ? 1.30f : (Kin == KinLizardFolk ? 1.18f : 1.0f); }
/** And how much thicker the neck under it. */
inline float KinNeckSize(int32 Kin) { return Kin == KinSerpentrix ? 1.20f : (Kin == KinLizardFolk ? 1.10f : 1.0f); }
