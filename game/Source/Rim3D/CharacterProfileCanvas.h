#pragma once

// The main character's profile is laid out on a 1920 x 1080 page scaled to the screen: the page, and the small pieces every
// one of its pages is drawn with (docs/design/character-profile.md). Used by CharacterProfileSubsystem.cpp and
// CharacterProfileWorkshop.cpp.

#include "CoreMinimal.h"
#include "Engine/Texture.h"

#include <imgui.h>

#include "ColonyHudStyle.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Sim.h"

#include <string>

/** The 1920 x 1080 page on the screen: positions, text and boxes in its units. */
struct FCpCanvas
{
	ImDrawList* Draw = nullptr;
	ImVec2 Origin;
	float S = 1.0f;

	ImVec2 At(float X, float Y) const { return ImVec2(Origin.x + X * S, Origin.y + Y * S); }

	/** Text at a size in page pixels. `Align` 0 left, 0.5 centred, 1 right of X; wrapped at `Wrap` if above 0. Returns its height. */
	float Text(float X, float Y, float Size, const ImVec4& Color, const FString& Value, float Align = 0.0f, float Wrap = 0.0f) const
	{
		const FTCHARToUTF8 Utf8(*Value);
		ImFont* Font = ImGui::GetFont();
		const ImVec2 Room = Font->CalcTextSizeA(Size * S, FLT_MAX, Wrap * S, Utf8.Get(), Utf8.Get() + Utf8.Length());
		const ImVec2 Corner = At(X, Y);
		Draw->AddText(Font, Size * S, ImVec2(Corner.x - Room.x * Align, Corner.y), ImGui::GetColorU32(Color), Utf8.Get(), Utf8.Get() + Utf8.Length(), Wrap * S);
		return Room.y / S;
	}

	/** The widest text that fits `Room` page pixels: cut with "..." when it is longer. */
	FString Fit(const FString& Value, float Size, float Room) const
	{
		ImFont* Font = ImGui::GetFont();
		const auto Wide = [&](const FString& Part)
		{
			const FTCHARToUTF8 Utf8(*Part);
			return Font->CalcTextSizeA(Size * S, FLT_MAX, 0.0f, Utf8.Get(), Utf8.Get() + Utf8.Length()).x / S;
		};
		if (Wide(Value) <= Room)
		{
			return Value;
		}
		FString Cut = Value;
		while (Cut.Len() > 1 && Wide(Cut + TEXT("...")) > Room)
		{
			Cut.LeftChopInline(1);
		}
		return Cut.TrimEnd() + TEXT("...");
	}

	void Fill(float X, float Y, float W, float H, const ImVec4& Color, float Round = 0.0f) const
	{
		Draw->AddRectFilled(At(X, Y), At(X + W, Y + H), ImGui::GetColorU32(Color), Round * S);
	}

	void Edge(float X, float Y, float W, float H, const ImVec4& Color, float Thick = 1.0f, float Round = 0.0f) const
	{
		Draw->AddRect(At(X, Y), At(X + W, Y + H), ImGui::GetColorU32(Color), Round * S, FMath::Max(1.0f, Thick * S));
	}

	/** A bar with a share filled. */
	void Bar(float X, float Y, float W, float H, float Share, const ImVec4& Color) const
	{
		Fill(X, Y, W, H, ImVec4(0.0f, 0.0f, 0.0f, 0.55f), H * 0.5f);
		const float Part = FMath::Clamp(Share, 0.0f, 1.0f);
		if (Part > 0.0f)
		{
			Fill(X, Y, FMath::Max(H, W * Part), H, Color, H * 0.5f);
		}
	}

	/** A panel: dark glass, a thin jade edge, brighter along the top. */
	void Panel(float X, float Y, float W, float H) const
	{
		Fill(X, Y, W, H, ImVec4(0.030f, 0.050f, 0.043f, 0.80f));
		Edge(X, Y, W, H, ColonyHud::Border());
		Fill(X, Y, 44.0f, 3.0f, ColonyHud::Accent());
	}

	void Heading(float X, float Y, const FString& Value) const { Text(X, Y, 22.0f, ColonyHud::Accent(), Value.ToUpper()); }

	void Icon(UTexture* Picture, float X, float Y, float Size, bool bDim = false) const
	{
		if (Picture)
		{
			const uint32 Tint = bDim ? IM_COL32(120, 125, 122, 150) : IM_COL32(255, 255, 255, 255);
			Draw->AddImage(ImTextureRef(Picture), At(X, Y), At(X + Size, Y + Size), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), Tint);
		}
	}
};

/** The bones of the page. */
inline constexpr float CpTop = 140.0f;
inline constexpr float CpBottom = 1012.0f;
inline constexpr float CpLeft = 52.0f;
inline constexpr float CpRight = 1868.0f;

inline ImVec4 CpBoxBg() { return ImVec4(0.050f, 0.080f, 0.070f, 0.92f); }
inline ImVec4 CpPage() { return ImVec4(0.040f, 0.070f, 0.060f, 1.0f); }

inline FString CpCap(const std::string& Value)
{
	FString Out = UTF8_TO_TCHAR(Value.c_str());
	if (!Out.IsEmpty())
	{
		Out[0] = FChar::ToUpper(Out[0]);
	}
	return Out;
}

inline FString CpLabel(const colony::Sim& Sim, colony::DefId Def)
{
	return Def.valid() ? CpCap(Sim.defs().get(Def).label()) : FString();
}

inline FString CpQuality(int32 Quality)
{
	static const TCHAR* const Names[] = {TEXT("Awful"), TEXT("Poor"), TEXT("Normal"), TEXT("Good"), TEXT("Excellent"), TEXT("Masterwork"), TEXT("Legendary")};
	return Quality >= 0 && Quality < UE_ARRAY_COUNT(Names) ? FString(Names[Quality]) : FString();
}

inline ImVec4 CpShareColor(float Share)
{
	return Share >= 0.75f ? ColonyHud::Good() : Share >= 0.4f ? ColonyHud::Ember() : ColonyHud::Bad();
}

struct FCpClick
{
	bool bHovered = false;
	bool bLeft = false;
	bool bRight = false;
};

/** An invisible button over a rectangle of the page. */
inline FCpClick CpPress(const FCpCanvas& C, const char* Id, float X, float Y, float W, float H)
{
	FCpClick Out;
	ImGui::SetCursorScreenPos(C.At(X, Y));
	ImGui::InvisibleButton(Id, ImVec2(W * C.S, H * C.S), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
	Out.bHovered = ImGui::IsItemHovered();
	Out.bLeft = ImGui::IsItemClicked(ImGuiMouseButton_Left);
	Out.bRight = ImGui::IsItemClicked(ImGuiMouseButton_Right);
	return Out;
}

/** A button drawn on the page: lit when it can be pressed. */
inline bool CpButton(const FCpCanvas& C, const char* Id, float X, float Y, float W, float H, const FString& Label, bool bEnabled = true, float Size = 20.0f)
{
	const FCpClick Click = CpPress(C, Id, X, Y, W, H);
	C.Fill(X, Y, W, H, !bEnabled ? ColonyHud::Locked() : Click.bHovered ? ColonyHud::AccentHover() : ColonyHud::AccentDark());
	C.Edge(X, Y, W, H, bEnabled ? ColonyHud::Accent() : ColonyHud::ButtonBorder());
	C.Text(X + W * 0.5f, Y + (H - Size) * 0.5f - 1.0f, Size, bEnabled ? ColonyHud::TextMain() : ColonyHud::TextFaint(), Label, 0.5f);
	return bEnabled && Click.bLeft;
}

/** Draws a small button whose press was already read (so that it can lie over a bigger one). */
inline void CpSmallButton(const FCpCanvas& C, const FCpClick& Click, float X, float Y, float W, float H, const FString& Label)
{
	C.Fill(X, Y, W, H, Click.bHovered ? ColonyHud::AccentHover() : ColonyHud::AccentDark());
	C.Edge(X, Y, W, H, ColonyHud::Accent());
	C.Text(X + W * 0.5f, Y + (H - 17.0f) * 0.5f - 1.0f, 17.0f, ColonyHud::TextMain(), Label, 0.5f);
}

inline void CpTip(const FString& Title, const FString& Body)
{
	ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 18.0f, 0.0f));
	ImGui::BeginTooltip();
	ColonyHud::TextColored(ColonyHud::Accent(), Title);
	ImGui::PushTextWrapPos(0.0f);
	ImGui::TextUnformatted(TCHAR_TO_UTF8(*Body));
	ImGui::PopTextWrapPos();
	ImGui::EndTooltip();
}
