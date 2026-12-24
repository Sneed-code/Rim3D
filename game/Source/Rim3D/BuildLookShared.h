#pragma once

#include "CoreMinimal.h"
#include "Materials/MaterialInterface.h"
#include "UObject/Package.h"

/**
 * A finished model shown part by part while it is built (docs/design/build-stages.md), shared by UBuildingSubsystem and the
 * BuildLook commandlet. Each building material has a twin beside it (<name>_Build, made by -run=BuildLook) that cuts away
 * what is not on yet; only a building site is drawn with the twins, so finished buildings cost nothing more. How far a site
 * has got goes in the damage look's per-instance number (WetnessShared::DamageDataIndex), which is 0 to 1 for a finished
 * building: 2 to 3 lays a floor or roof across, board by board; UpBase and more closes it from the bottom up to a height.
 */
namespace BuildLookShared
{
	inline const TCHAR* const TwinSuffix = TEXT("_Build");
	constexpr float AcrossBase = 2.0f;
	constexpr float UpBase = 100000.0f;
	/** The height of a course (cm): a piece of it is on once the cut is one to two courses over its foot. */
	constexpr float CourseCm = 30.0f;

	/** The number for a slab `Cover` (0 to 1) laid. */
	inline float Across(float Cover)
	{
		return AcrossBase + FMath::Clamp(Cover, 0.0f, 1.0f);
	}

	/** The number for a model standing from FootCm to TopCm (world heights), `Cover` of it on. */
	inline float Up(float FootCm, float TopCm, float Cover)
	{
		return UpBase + FootCm + FMath::Clamp(Cover, 0.0f, 1.0f) * (TopCm - FootCm + 2.0f * CourseCm);
	}

	inline FString TwinPath(const UMaterialInterface& Material)
	{
		const FString Package = Material.GetOutermost()->GetName() + TwinSuffix;
		return Package + TEXT(".") + Material.GetName() + TwinSuffix;
	}
}
