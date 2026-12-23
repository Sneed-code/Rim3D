#pragma once

#include "CoreMinimal.h"

/**
 * One lamp for the whole game (docs/design/lamps.md), shared by ULampSubsystem, whoever draws lamps and the LampArt commandlet.
 * Every lamp's glass and metal is the material slot RimLamp (tools/lamps/fit.py puts it there), drawn with M_RimLamp: by day
 * one sees the silver bowl, the glass and the bulb, after dark they burn.
 */
namespace LampShared
{
	inline const TCHAR* const SlotName = TEXT("RimLamp");
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Lamps");
	inline const TCHAR* const MaterialName = TEXT("M_RimLamp");
	inline const TCHAR* const MaterialPath = TEXT("/Game/Rim3D/Generated/Lamps/M_RimLamp.M_RimLamp");
	inline const TCHAR* const CollectionName = TEXT("MPC_Lamps");
	inline const TCHAR* const CollectionPath = TEXT("/Game/Rim3D/Generated/Lamps/MPC_Lamps.MPC_Lamps");
	/** 0 broad day .. 1 night: lamps on their own switch on one after another in between. */
	inline const FName NightParam(TEXT("LampNight"));

	/** What a lamp is doing. Nothing written means Auto. */
	constexpr float Auto = 0.0f;    // burns after dark
	constexpr float Off = 1.0f;     // no power, no fuel, nobody at the wheel
	constexpr float On = 3.0f;      // burns whatever the hour; 2 to 3 is dimmer
	constexpr float Broken = 4.0f;  // cracked glass, dead bulb

	/** Where the state is written: per-instance custom data of instanced meshes (after WetnessShared::DamageDataIndex) ... */
	constexpr int32 InstanceDataIndex = 8;
	/** ... or custom primitive data of a mesh of its own. */
	constexpr int32 PrimitiveDataIndex = 34;

	/** How dark it is outside for lamps, from the sun's height in degrees. */
	inline float NightOf(float SunElevation)
	{
		return FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp((5.0f - SunElevation) / 9.0f, 0.0f, 1.0f));
	}

	/** A building's lamp: `bLit` as the sim says (power, fuel, switch), `Damage` 0 whole to 1 gone. Under a roof it burns by
	 * day too, outdoors only after dark. */
	inline float StateOf(bool bLit, bool bRoofed, float Damage)
	{
		if (!bLit)
		{
			return Damage >= 0.5f ? Broken : Off;
		}
		return bRoofed ? On : Auto;
	}
}
