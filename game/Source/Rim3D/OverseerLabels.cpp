// Overseer overlays over the world (docs/design/ui-layout.md):
// - Hold Alt: every item lying on the map gets a label saying what it is (sneed 2026-12-11, "so they are easily visible").
// - A building being deconstructed shows the hit points it loses, as rising numbers and a bar (sneed 2026-12-11).
#include "OverseerSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"

#include <imgui.h>

#include "LevelsSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Snapshot.h"

#include <string>

namespace
{
	TAutoConsoleVariable<int32> GOverseerItemLabels(
		TEXT("Overseer.ItemLabels"), 0, TEXT("Item labels in the overseer view: 0 while Alt is held, 1 always (smoke tests)."), ECVF_Default);
	constexpr int32 LabelsMax = 400;          // labels in one frame at most (nearest the middle of the screen first)
	constexpr float TakenDownNumberSeconds = 1.2f;
	constexpr double TakenDownNumberEvery = 0.6;  // a number for what it lost in the last 0.6 s, as hits would come

	FString LabelsCapitalised(const std::string& Text)
	{
		FString Out = UTF8_TO_TCHAR(Text.c_str());
		if (!Out.IsEmpty())
		{
			Out[0] = FChar::ToUpper(Out[0]);
		}
		return Out;
	}
}

void UOverseerSubsystem::DrawItemLabels(const USimSubsystem& Bridge)
{
	ItemLabelsDrawn = 0;
	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!PC || !IsOverseerCamera() || !Bridge.GetDefs())
	{
		return;
	}
	if (GOverseerItemLabels.GetValueOnGameThread() == 0 && !PC->IsInputKeyDown(EKeys::LeftAlt) && !PC->IsInputKeyDown(EKeys::RightAlt))
	{
		return;
	}
	if (ImGui::GetCurrentContext() == nullptr || ImGui::GetIO().WantTextInput)
	{
		return;  // typing a name or a number
	}
	const colony::DefDatabase& Defs = *Bridge.GetDefs();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	const int32 TopLevel = ULevelsSubsystem::TopShownLevel(GetWorld());
	const ImVec2 Display = ImGui::GetIO().DisplaySize;
	const ImVec2 Middle(Display.x * 0.5f, Display.y * 0.5f);
	struct FLabel
	{
		ImVec2 At;
		FString Text;
		bool bGear = false;
		bool bForbidden = false;
		float Order = 0.0f;
	};
	TArray<FLabel> Labels;
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Item || View.level > TopLevel || (TopLevel == colony::Map::kDeepLevel && View.level != TopLevel) || !View.def.valid() || View.def.value >= Defs.size())
		{
			continue;
		}
		FVector2D Screen;
		const FVector At = Bridge.SimToWorld(View.x, View.y, View.level) + FVector(0.0, 0.0, 15.0);
		if (!PC->ProjectWorldLocationToScreen(At, Screen, true) || Screen.X < -50.0 || Screen.Y < -20.0 || Screen.X > Display.x + 50.0 ||
			Screen.Y > Display.y + 20.0)
		{
			continue;
		}
		const colony::Def& Def = Defs.get(View.def);
		FLabel& Label = Labels.AddDefaulted_GetRef();
		Label.At = ImVec2(static_cast<float>(Screen.X), static_cast<float>(Screen.Y));
		Label.Text = LabelsCapitalised(Def.label());
		if (View.stuff.valid() && View.stuff.value < Defs.size())
		{
			Label.Text = LabelsCapitalised(Defs.get(View.stuff).label()) + TEXT(" ") + FString(UTF8_TO_TCHAR(Def.label().c_str()));
		}
		if (View.stackCount > 1)
		{
			Label.Text += FString::Printf(TEXT(" x%d"), View.stackCount);
		}
		Label.bGear = Def.has("apparel") || Def.has("verbs") || Def.has("weaponSlot") || Def.has("tools");
		Label.bForbidden = View.forbidden;
		const float DX = Label.At.x - Middle.x;
		const float DY = Label.At.y - Middle.y;
		Label.Order = DX * DX + DY * DY;
	}
	Labels.Sort([](const FLabel& A, const FLabel& B) { return A.Order < B.Order; });
	if (Labels.Num() > LabelsMax)
	{
		Labels.SetNum(LabelsMax);
	}
	// Over the world, under the panels. A label that would sit on one already drawn moves down a line (up to three).
	ImDrawList* Draw = ImGui::GetBackgroundDrawList();
	ImFont* Font = ImGui::GetFont();
	const float Size = ImGui::GetFontSize();
	const float PadX = Size * 0.35f;
	const float PadY = Size * 0.15f;
	TArray<FBox2f> Taken;
	for (const FLabel& Label : Labels)
	{
		const FTCHARToUTF8 Utf8(*Label.Text);
		const ImVec2 Extent = Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get());
		const float W = Extent.x + PadX * 2.0f;
		const float H = Extent.y + PadY * 2.0f;
		FBox2f Box(FVector2f(Label.At.x - W * 0.5f, Label.At.y - H - 4.0f), FVector2f(Label.At.x + W * 0.5f, Label.At.y - 4.0f));
		for (int32 Try = 0; Try < 3; ++Try)
		{
			bool bOverlap = false;
			for (const FBox2f& Other : Taken)
			{
				bOverlap = bOverlap || Other.Intersect(Box);
			}
			if (!bOverlap)
			{
				break;
			}
			Box = Box.ShiftBy(FVector2f(0.0f, H + 1.0f));
		}
		Taken.Add(Box);
		const ImU32 Back = IM_COL32(12, 14, 16, 200);
		const ImU32 Edge = Label.bForbidden ? IM_COL32(230, 70, 60, 230) : Label.bGear ? IM_COL32(255, 210, 60, 200) : IM_COL32(150, 160, 165, 160);
		const ImU32 Ink = Label.bForbidden ? IM_COL32(255, 150, 140, 255) : Label.bGear ? IM_COL32(255, 228, 140, 255) : IM_COL32(235, 238, 240, 255);
		Draw->AddCircleFilled(Label.At, 3.0f, Edge);
		Draw->AddRectFilled(ImVec2(Box.Min.X, Box.Min.Y), ImVec2(Box.Max.X, Box.Max.Y), Back, 3.0f);
		Draw->AddRect(ImVec2(Box.Min.X, Box.Min.Y), ImVec2(Box.Max.X, Box.Max.Y), Edge, 3.0f);
		Draw->AddText(Font, Size, ImVec2(Box.Min.X + PadX, Box.Min.Y + PadY), Ink, Utf8.Get());
		++ItemLabelsDrawn;
	}
}

void UOverseerSubsystem::DrawDeconstructDamage(const USimSubsystem& Bridge, float DeltaTime)
{
	const double Now = FPlatformTime::Seconds();
	const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
	TSet<uint32> Seen;
	for (const colony::ThingView& View : Snapshot.things)
	{
		if (View.category != colony::ThingCategory::Building || !View.markedForDeconstruct || View.maxHitPoints <= 0)
		{
			continue;
		}
		const uint32 Key = static_cast<uint32>(entt::to_integral(View.id));
		Seen.Add(Key);
		FTakenDown& Down = TakenDown.FindOrAdd(Key);
		const FVector At = Bridge.SimToWorld(View.x, View.y, View.level) + FVector(0.0, 0.0, 170.0);
		// Only drops seen from one frame to the next count (not one from before the overseer view was up again).
		if (Down.MaxHp > 0 && Now - Down.LastSeen < 1.0 && View.hitPoints < Down.LastHp)
		{
			Down.Pending += static_cast<float>(Down.LastHp - View.hitPoints);
		}
		Down.LastHp = View.hitPoints;
		Down.MaxHp = View.maxHitPoints;
		Down.LastSeen = Now;
		Down.At = At;
		if (Down.Pending >= 1.0f && Now >= Down.NextNumber)
		{
			TakenDownNumbers.Add({At + FVector(FMath::FRandRange(-20.0, 20.0), FMath::FRandRange(-20.0, 20.0), 0.0), Down.Pending, 0.0f});
			++TakenDownNumbersShown;
			Down.Pending = 0.0f;
			Down.NextNumber = Now + TakenDownNumberEvery;
		}
	}
	for (auto It = TakenDown.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			// Gone (taken down) or no longer marked: what it lost last still shows.
			if (It.Value().Pending >= 1.0f && Now - It.Value().LastSeen < 1.0)
			{
				TakenDownNumbers.Add({It.Value().At, It.Value().Pending, 0.0f});
				++TakenDownNumbersShown;
			}
			It.RemoveCurrent();
		}
	}
	for (FTakenDownNumber& Number : TakenDownNumbers)
	{
		Number.Age += DeltaTime;
	}
	TakenDownNumbers.RemoveAll([](const FTakenDownNumber& Number) { return Number.Age >= TakenDownNumberSeconds; });
	while (TakenDownNumbers.Num() > 60)
	{
		TakenDownNumbers.RemoveAt(0);
	}

	APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (!PC || ImGui::GetCurrentContext() == nullptr || (TakenDown.IsEmpty() && TakenDownNumbers.IsEmpty()))
	{
		return;
	}
	ImDrawList* Draw = ImGui::GetBackgroundDrawList();
	ImFont* Font = ImGui::GetFont();
	const float Scale = FMath::Clamp(ImGui::GetIO().DisplaySize.y / 1080.0f, 1.0f, 2.0f);
	// The bar over each one being taken apart (only once it has lost some): red over dark, as a health bar.
	for (const TPair<uint32, FTakenDown>& Entry : TakenDown)
	{
		const FTakenDown& Down = Entry.Value;
		if (Down.MaxHp <= 0 || Down.LastHp >= Down.MaxHp)
		{
			continue;
		}
		FVector2D Screen;
		if (!PC->ProjectWorldLocationToScreen(Down.At, Screen, true))
		{
			continue;
		}
		const float W = 64.0f * Scale;
		const float H = 7.0f * Scale;
		const ImVec2 Min(static_cast<float>(Screen.X) - W * 0.5f, static_cast<float>(Screen.Y));
		const float Share = FMath::Clamp(static_cast<float>(Down.LastHp) / static_cast<float>(Down.MaxHp), 0.0f, 1.0f);
		Draw->AddRectFilled(Min, ImVec2(Min.x + W, Min.y + H), IM_COL32(20, 20, 20, 210), 2.0f);
		Draw->AddRectFilled(ImVec2(Min.x + 1.0f, Min.y + 1.0f), ImVec2(Min.x + 1.0f + (W - 2.0f) * Share, Min.y + H - 1.0f), IM_COL32(215, 70, 50, 235), 2.0f);
		const FString Text = FString::Printf(TEXT("%d / %d"), Down.LastHp, Down.MaxHp);
		const FTCHARToUTF8 Utf8(*Text);
		const float Size = ImGui::GetFontSize() * 0.85f;
		const ImVec2 Extent = Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get());
		Draw->AddText(Font, Size, ImVec2(static_cast<float>(Screen.X) - Extent.x * 0.5f + 1.0f, Min.y + H + 2.0f + 1.0f), IM_COL32(0, 0, 0, 200), Utf8.Get());
		Draw->AddText(Font, Size, ImVec2(static_cast<float>(Screen.X) - Extent.x * 0.5f, Min.y + H + 2.0f), IM_COL32(240, 220, 200, 255), Utf8.Get());
	}
	// The numbers rise and fade, in the sandstone orange of structure damage (Fight damage numbers).
	for (const FTakenDownNumber& Number : TakenDownNumbers)
	{
		FVector2D Screen;
		if (!PC->ProjectWorldLocationToScreen(Number.At, Screen, true))
		{
			continue;
		}
		const float T = Number.Age / TakenDownNumberSeconds;
		const float Size = ImGui::GetFontSize() * (T < 0.1f ? 1.9f - T * 4.0f : 1.5f);
		const float Alpha = T < 0.5f ? 1.0f : 1.0f - (T - 0.5f) / 0.5f;
		const FString Text = FString::Printf(TEXT("-%.0f"), Number.Amount);
		const FTCHARToUTF8 Utf8(*Text);
		const ImVec2 Extent = Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Utf8.Get());
		const ImVec2 At(static_cast<float>(Screen.X) - Extent.x * 0.5f, static_cast<float>(Screen.Y) - Extent.y - 50.0f * Scale * T);
		Draw->AddText(Font, Size, ImVec2(At.x + 2.0f, At.y + 2.0f), IM_COL32(0, 0, 0, static_cast<int>(200 * Alpha)), Utf8.Get());
		Draw->AddText(Font, Size, At, IM_COL32(235, 160, 95, static_cast<int>(255 * Alpha)), Utf8.Get());
	}
}
