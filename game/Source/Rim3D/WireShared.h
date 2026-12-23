#pragma once

#include "CoreMinimal.h"

/** The hanging wire's own art (docs/design/power-wires.md), shared by UWireSubsystem and the WireArt commandlet. */
namespace WireShared
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Wires");
	inline const TCHAR* const MeshName = TEXT("SM_PowerWire");
	inline const TCHAR* const MeshPath = TEXT("/Game/Rim3D/Generated/Wires/SM_PowerWire.SM_PowerWire");
	inline const TCHAR* const MaterialName = TEXT("M_PowerWire");
	inline const TCHAR* const MaterialPath = TEXT("/Game/Rim3D/Generated/Wires/M_PowerWire.M_PowerWire");

	/** The mesh is one straight wire 1 m long along +X; an instance stretches it from end to end, the material bends it. */
	constexpr float RadiusCm = 0.6f;       // as WireRopeRules::radiusM
	constexpr int32 Segments = 28;
	constexpr int32 Sides = 6;

	/** Per-instance custom data. */
	constexpr int32 SagData = 0;      // cm under the straight line at the middle
	constexpr int32 LengthData = 1;   // metres of wire, for the strands' pattern
	constexpr int32 SwayData = 2;     // 1 swings in the wind, 0 a piece of a loose wire (the rope moves it)
	constexpr int32 SeedData = 3;     // 0 to 1, so neighbours don't swing together
	constexpr int32 DataFloats = 4;
}
