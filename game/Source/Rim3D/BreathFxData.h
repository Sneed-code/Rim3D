#pragma once

#include "CoreMinimal.h"

/** What the breath pictures and the code that draws them agree on (docs/design/smoking.md; made by the BreathArt commandlet). */
namespace BreathFxData
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Breath");
	inline const TCHAR* const SmokeMaterial = TEXT("/Game/Rim3D/Generated/Breath/M_BreathSmoke.M_BreathSmoke");
	inline const TCHAR* const EmberMaterial = TEXT("/Game/Rim3D/Generated/Breath/M_BreathEmber.M_BreathEmber");

	// Smoke, per instance.
	constexpr int32 DataLook = 0;     // which of the 16 pictures
	constexpr int32 DataOpacity = 1;
	constexpr int32 DataBlue = 2;     // 0 breathed out, 1 straight off the ember
	constexpr int32 DataSoft = 3;     // cm over which it goes soft where it meets a face or a wall
	constexpr int32 DataCount = 4;
	// Ember: 0 how bright, 1 how hot its colour is.
	constexpr int32 EmberCount = 2;
}
