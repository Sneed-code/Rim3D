#include "ScreenNotices.h"

#include "GameClock.h"

#include "HAL/PlatformTime.h"

#include <imgui.h>

#include "ColonyHudStyle.h"

namespace
{
	struct FScreenNotice
	{
		FString Text;
		FColor Color = FColor::White;
		double Until = 0.0;
		int32 Key = 0;
	};
	TArray<FScreenNotice> GScreenNoticeList;
	constexpr int32 ScreenNoticeMax = 6;

	void ScreenNoticePrune()
	{
		const double Now = GameClock::Seconds();
		GScreenNoticeList.RemoveAll([Now](const FScreenNotice& Notice) { return Notice.Until <= Now; });
	}
}

void ScreenNotices::Add(const FString& Text, const FColor& Color, float Seconds, int32 Key)
{
	if (Text.IsEmpty())
	{
		return;
	}
	if (Key != 0)
	{
		GScreenNoticeList.RemoveAll([Key](const FScreenNotice& Notice) { return Notice.Key == Key; });
	}
	FScreenNotice Notice;
	Notice.Text = Text;
	Notice.Color = Color;
	Notice.Until = GameClock::Seconds() + FMath::Clamp(Seconds, 1.0f, 60.0f);  // never longer than a minute (sneed 2026-12-06)
	Notice.Key = Key;
	GScreenNoticeList.Add(Notice);
	while (GScreenNoticeList.Num() > ScreenNoticeMax)
	{
		GScreenNoticeList.RemoveAt(0);
	}
}

void ScreenNotices::Draw(float Bottom, float Scale)
{
	ScreenNoticePrune();
	if (GScreenNoticeList.IsEmpty())
	{
		return;
	}
	const ImGuiViewport* Viewport = ImGui::GetMainViewport();
	const double Now = GameClock::Seconds();
	ImDrawList* Draw = ImGui::GetForegroundDrawList();
	// About twice Unreal's debug text: the HUD's large size.
	const float Size = ImGui::GetFontSize() * 1.35f;
	const float Margin = 14.0f * Scale;
	float Y = Bottom - Margin;
	for (int32 Index = GScreenNoticeList.Num() - 1; Index >= 0; --Index)
	{
		const FScreenNotice& Notice = GScreenNoticeList[Index];
		const FTCHARToUTF8 Utf8(*Notice.Text);
		const ImVec2 TextSize = ImGui::GetFont()->CalcTextSizeA(Size, Viewport->Size.x * 0.5f, Viewport->Size.x * 0.5f, Utf8.Get());
		const float Fade = static_cast<float>(FMath::Clamp((Notice.Until - Now) / 0.6, 0.0, 1.0));
		const float Pad = 8.0f * Scale;
		const ImVec2 Max(Viewport->Pos.x + Viewport->Size.x - Margin, Y);
		const ImVec2 Min(Max.x - TextSize.x - 2.0f * Pad, Y - TextSize.y - 2.0f * Pad);
		Draw->AddRectFilled(Min, Max, IM_COL32(8, 18, 15, static_cast<int32>(200.0f * Fade)), 4.0f * Scale);
		Draw->AddText(ImGui::GetFont(), Size, ImVec2(Min.x + Pad, Min.y + Pad), IM_COL32(Notice.Color.R, Notice.Color.G, Notice.Color.B, static_cast<int32>(255.0f * Fade)),
			Utf8.Get(), nullptr, Viewport->Size.x * 0.5f);
		Y = Min.y - 6.0f * Scale;
	}
}

int32 ScreenNotices::CountShowing()
{
	ScreenNoticePrune();
	return GScreenNoticeList.Num();
}
