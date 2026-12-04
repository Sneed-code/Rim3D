#pragma once

#include "CoreMinimal.h"

// Names shared by the effect drawing (UBlastFxSubsystem's Codex effects) and the commandlet that makes them
// (Rim3DEditor/FxArtCommandlet), docs/design/blast-draw.md "Codex effects".

namespace FxArtData
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Fx");

	// The Codex effects (batch 19, tools/codex_assets/FX_*.md): M_<Name> and T_<Name> in Folder, in the order of
	// UBlastFxSubsystem::EFx.
	inline const TCHAR* const Names[] = {TEXT("FX_SparkShower"), TEXT("FX_ElectricArc"), TEXT("FX_PlasmaImpact"), TEXT("FX_MagneticField"), TEXT("FX_PsychicDistortion")};
	constexpr int32 Count = 5;

	// Per-instance custom data of M_FX_*: the flipbook frame (0 .. 63), opacity, tint RGB, brightness.
	constexpr int32 DataFrame = 0;
	constexpr int32 DataOpacity = 1;
	constexpr int32 DataTintR = 2;
	constexpr int32 DataTintG = 3;
	constexpr int32 DataTintB = 4;
	constexpr int32 DataBright = 5;
	constexpr int32 Floats = 6;
}
