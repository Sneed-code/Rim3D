#pragma once

#include "CoreMinimal.h"

/** What the art step lava-art (SpellArtCommandlet -Lava) makes; ULavaSubsystem draws with it (docs/design/volcano.md "The look"). */
namespace LavaFxData
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Lava");
	/** The surface of a flow, cold rock and glow in one (VolcanoLook.ush LavaSkin). */
	inline const TCHAR* const LavaMaterial = TEXT("/Game/Rim3D/Generated/Lava/M_Lava.M_Lava");
	/** Smoke and steam, marched through (VolcanoLook.ush VolcanoPlume). */
	inline const TCHAR* const PlumeMaterial = TEXT("/Game/Rim3D/Generated/Lava/M_VolcanoPlume.M_VolcanoPlume");
	/** Clots of melt in the air, bombs, embers and flakes of ash: an instance each, its heat and how light it is in the custom data. */
	inline const TCHAR* const ClotMaterial = TEXT("/Game/Rim3D/Generated/Lava/M_LavaClot.M_LavaClot");
	constexpr int32 ClotData = 2;
	/** Obsidian, lava rock and cinder (VolcanoRock.ush), on what stands and lies on a volcano; the instance's custom data says which (1, 0, -1). */
	inline const TCHAR* const RockMaterial = TEXT("/Game/Rim3D/Generated/Lava/M_VolcanoRock.M_VolcanoRock");
	/** Its scans, an array the art step terrain-materials makes: the ground's material reads them as well. */
	inline const TCHAR* const RockScan = TEXT("/Game/Rim3D/Generated/Terrain/Textures/T_VolcanoRock");
	/** The models of ColonySim/VolcanoShards.h: <Folder>/<name>_<n>. */
	inline const TCHAR* const ObsidianModel = TEXT("SM_Obsidian");
	inline const TCHAR* const BoulderModel = TEXT("SM_LavaBoulder");
	inline const TCHAR* const SplinterModel = TEXT("SM_ObsidianSplinters");
	/** A stack of mined obsidian (data/defs/Things/Items.json). */
	inline const TCHAR* const HeapModel = TEXT("SM_Obsidian_Heap");
	/** How high a column stands that a full eruption of power 1 sends up, metres, and how far it spreads: VolcanoPlume has the same. */
	inline float PlumeTop(float Smoke, float Power) { return FMath::Lerp(140.0f, 760.0f, FMath::SmoothStep(0.05f, 1.0f, Smoke)) * FMath::Pow(FMath::Max(Power, 0.2f), 0.45f); }
}
