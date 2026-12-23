#pragma once

#include "CoreMinimal.h"

/** Names shared by UDistrictSubsystem and the DistrictArt commandlet (docs/design/city-district-rules.md). */
namespace DistrictShared
{
	inline const TCHAR* const NightFolder = TEXT("/Game/Rim3D/Generated/District/Materials");
	inline const TCHAR* const NightName = TEXT("MPC_District");
	inline const TCHAR* const NightPath = TEXT("/Game/Rim3D/Generated/District/Materials/MPC_District.MPC_District");
	/** 0 by day .. 1 after dark: every lit window, lamp and sign of the city glows by it. */
	inline const FName NightParam(TEXT("Night"));
}
