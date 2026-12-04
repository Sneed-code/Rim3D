#pragma once

// A small heart over a pawn having lovin (docs/design/lovin.md "What Unreal sees"): drawn by the overseer panels and by
// the hands-on HUD, so it shows in both views. Abstract: the couple stays under the covers; the heart is all there is.

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "SimSubsystem.h"

#include <imgui.h>

#include "ColonySim/Snapshot.h"

namespace LovinHearts
{
	inline void DrawHeart(ImDrawList* Draw, ImVec2 Centre, float Size, ImU32 Colour)
	{
		// Two lobes and a point.
		const float R = Size * 0.3f;
		Draw->AddCircleFilled(ImVec2(Centre.x - R * 0.95f, Centre.y - R * 0.4f), R, Colour, 16);
		Draw->AddCircleFilled(ImVec2(Centre.x + R * 0.95f, Centre.y - R * 0.4f), R, Colour, 16);
		Draw->AddTriangleFilled(ImVec2(Centre.x - R * 1.9f, Centre.y - R * 0.1f), ImVec2(Centre.x + R * 1.9f, Centre.y - R * 0.1f),
			ImVec2(Centre.x, Centre.y + Size * 0.55f), Colour);
	}

	inline void Draw(UWorld* World, const USimSubsystem& Bridge, float Scale)
	{
		APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
		if (!PC)
		{
			return;
		}
		const ImGuiViewport* Viewport = ImGui::GetMainViewport();
		ImDrawList* List = ImGui::GetForegroundDrawList();
		const double Seconds = World->GetTimeSeconds();
		for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
		{
			if (!View.lovin || View.category != colony::ThingCategory::Pawn || View.dead)
			{
				continue;
			}
			// One over each partner; self-lovin a smaller one.
			FVector At;
			if (!Bridge.GetBlendedLocation(View.id, At))
			{
				continue;
			}
			FVector2D Screen;
			if (!PC->ProjectWorldLocationToScreen(At + FVector(0.0, 0.0, 90.0), Screen, true))
			{
				continue;
			}
			const float Beat = 1.0f + 0.12f * FMath::Sin(static_cast<float>(Seconds) * 5.0f + static_cast<float>(entt::to_integral(View.id)));
			const float Size = (View.lovinPose == 3 ? 14.0f : 20.0f) * Scale * Beat;
			const ImVec2 Centre(Viewport->Pos.x + static_cast<float>(Screen.X), Viewport->Pos.y + static_cast<float>(Screen.Y));
			DrawHeart(List, ImVec2(Centre.x + 1.5f * Scale, Centre.y + 1.5f * Scale), Size, IM_COL32(20, 6, 10, 140));
			DrawHeart(List, Centre, Size, IM_COL32(236, 70, 110, 235));
		}
	}
}
