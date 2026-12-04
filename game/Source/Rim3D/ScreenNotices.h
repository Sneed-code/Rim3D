#pragma once

// Short notices and errors on screen ("Saved: quicksave", "Could not load ..."), drawn by the HUD just above the bottom
// right corner, at a readable size (sneed 2026-12-03: "errors should show just above the bottom right interface, x2
// bigger"). They used to go to Unreal's small debug text in the top left.

#include "CoreMinimal.h"

namespace ScreenNotices
{
	/** Shows `Text` for `Seconds`. A notice with the same `Key` (not 0) replaces the older one. */
	RIM3D_API void Add(const FString& Text, const FColor& Color, float Seconds, int32 Key = 0);

	/** Draws the notices still showing, bottom right, their lowest edge at `Bottom` (ImGui pixels). Needs an ImGui frame. */
	RIM3D_API void Draw(float Bottom, float Scale);

	/** How many notices are showing (smoke tests). */
	RIM3D_API int32 CountShowing();
}
