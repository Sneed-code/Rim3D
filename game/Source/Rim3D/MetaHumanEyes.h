#pragma once

#include "CoreMinimal.h"

/** "MetaHuman eyes" (the character screen's tick box, docs/design/makehuman.md): MetaHuman's own eye material laid on
 *  MakeHuman's eyeballs by the MetaHumanEyes commandlet, an instance with MetaHuman's preset look, in MakeHumanFolder.
 *  (Kept out of MakeHumanArt.h so the long MakeHuman body import does not run again when this changes.) */
inline const TCHAR* const MakeHumanMhEyeInstance = TEXT("MI_MH_EyeReal");

/** The lifelike eye (docs/design/eyes.md): what people wear while "Lifelike people" is ticked (EyeLife commandlet). */
inline const TCHAR* const MakeHumanEyeLifeMaterial = TEXT("M_MH_EyeLife");

/** The lashes that go with it, single hairs (tools/makehuman/lash_cards.py), and the material slot they have on every body. */
inline const TCHAR* const MakeHumanLashLifeMaterial = TEXT("M_MH_LashLife");
inline const TCHAR* const MakeHumanLashLifeSlot = TEXT("eyelash_life");
