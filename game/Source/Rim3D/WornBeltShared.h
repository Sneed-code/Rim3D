#pragma once

#include "CoreMinimal.h"

/** A worn shield belt's own art (docs/design/shield-belts.md), shared by UWornBeltSubsystem and the BeltArt commandlet. The
 *  units (generators and pods) are ordinary models: assets/codex_art.json, named as in ColonySim/BeltWear.h. */
namespace WornBeltShared
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Belts");
	inline const TCHAR* const StrapName = TEXT("M_ShieldBeltWeb");
	inline const TCHAR* const StrapPath = TEXT("/Game/Rim3D/Generated/Belts/M_ShieldBeltWeb.M_ShieldBeltWeb");
}
