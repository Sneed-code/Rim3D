#pragma once

#include "CoreMinimal.h"

/** What the art step mind-art (MindArtCommandlet) makes and UAbilitySubsystem draws with. */
namespace MindArtData
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Mind");
	inline const TCHAR* const OutlineMaterial = TEXT("/Game/Rim3D/Generated/Mind/M_MindOutline.M_MindOutline");
	inline const TCHAR* const FieldMaterial = TEXT("/Game/Rim3D/Generated/Mind/M_MindField.M_MindField");
	inline const TCHAR* const DotMaterial = TEXT("/Game/Rim3D/Generated/Mind/M_MindDot.M_MindDot");

	/** Custom stencil values, clear of the overseer's (1 to 4) and the painted skin's (77). */
	constexpr int32 StencilCan = 41;    // it could be lifted
	constexpr int32 StencilThis = 42;   // the one the crosshair is on
	constexpr int32 StencilCannot = 43; // too heavy, bolted down...
	constexpr int32 StencilTarget = 44; // locked on to for the throw
}
