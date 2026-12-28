#pragma once

#include "CoreMinimal.h"

/** What the art step mind-art (MindArtCommandlet) makes and UAbilitySubsystem draws with. */
namespace MindArtData
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Mind");
	inline const TCHAR* const OutlineMaterial = TEXT("/Game/Rim3D/Generated/Mind/M_MindOutline.M_MindOutline");
	/** Who and what stands in a starless maw, for its caster's side (USpellSightSubsystem). */
	inline const TCHAR* const MawOutlineMaterial = TEXT("/Game/Rim3D/Generated/Mind/M_MawOutline.M_MawOutline");
	inline const TCHAR* const FieldMaterial = TEXT("/Game/Rim3D/Generated/Mind/M_MindField.M_MindField");
	/** The aim of every spell (USpellGuideSubsystem; its look is written in Rim3DEditor/SpellGuideShader.h). */
	inline const TCHAR* const GuideMaterial = TEXT("/Game/Rim3D/Generated/Mind/M_SpellGuide.M_SpellGuide");

	/** Custom stencil values, clear of the overseer's (1 to 4) and the painted skin's (77). */
	constexpr int32 StencilCan = 41;    // it could be lifted
	constexpr int32 StencilThis = 42;   // the one the crosshair is on
	constexpr int32 StencilCannot = 43; // too heavy, bolted down...
	constexpr int32 StencilTarget = 44; // locked on to for the throw
	constexpr int32 StencilFoe = 45;    // in a starless maw: an enemy
	constexpr int32 StencilFriend = 46;
	constexpr int32 StencilBuilt = 47;
	constexpr int32 StencilCalm = 48;   // an animal that means no harm
}
