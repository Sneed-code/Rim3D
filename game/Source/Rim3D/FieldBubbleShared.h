#pragma once

#include "CoreMinimal.h"

/** The force field bubble's own art (docs/design/field-bubble.md), shared by UFieldBubbleSubsystem and the BeltArt commandlet. */
namespace FieldBubbleShared
{
	inline const TCHAR* const Folder = TEXT("/Game/Rim3D/Generated/Belts");
	inline const TCHAR* const MaterialName = TEXT("M_FieldBubble");
	inline const TCHAR* const MaterialPath = TEXT("/Game/Rim3D/Generated/Belts/M_FieldBubble.M_FieldBubble");
	/** A ball of 1 m radius round its origin; its component's scale is the bubble's radius in metres. */
	inline const TCHAR* const MeshName = TEXT("SM_FieldBubble");
	inline const TCHAR* const MeshPath = TEXT("/Game/Rim3D/Generated/Belts/SM_FieldBubble.SM_FieldBubble");
	constexpr int32 Rings = 40;
	constexpr int32 Sides = 80;

	/** M_FieldBubble's parameters (FieldBubbleShader.hlsl). The hits: xyz the way from the middle, w how long ago. */
	constexpr int32 Hits = 4;
	inline const TCHAR* const HitNames[Hits] = {TEXT("HitA"), TEXT("HitB"), TEXT("HitC"), TEXT("HitD")};
	inline const TCHAR* const Life = TEXT("Life");      // since it came up, since it broke, how full, its own number
	inline const TCHAR* const Tint = TEXT("Tint");
	inline const TCHAR* const Radius = TEXT("Radius");  // metres
	inline const TCHAR* const On = TEXT("On");
	inline const TCHAR* const Gain = TEXT("Gain");
	/** An age that says "not happening". */
	constexpr float Never = 9.0f;
	/** How long it takes to fall apart. */
	constexpr float BreakSeconds = 1.1f;
	inline const FLinearColor Blue(0.26f, 0.62f, 1.0f, 1.0f);
}
