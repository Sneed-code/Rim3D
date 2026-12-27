#include "UiSounds.h"

#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"

#include <imgui.h>
#include <imgui_internal.h>

namespace
{
	TAutoConsoleVariable<int32> GUiSoundsOn(TEXT("Sound.Menus"), 1, TEXT("1: buttons, tabs, windows and orders make their small sounds, 0: silent."), ECVF_Default);

	constexpr ImGuiID UiSoundsOwner = 0x55495344;
	constexpr double UiSoundsSameGap = 0.06;    // the same cue again sooner than this is one sound
	constexpr double UiSoundsSliderGap = 0.05;  // ticks of a slider being dragged
	constexpr double UiSoundsActed = 0.35;      // a window that comes or goes within this of a click or a key was the player's doing
	constexpr float UiSoundsWindowShare = 0.12f;  // of the screen: smaller boxes come and go without a sound

	struct FUiSoundsState
	{
		TArray<FString> Due;
		TMap<FString, double> Last;
		ImGuiID WasActive = 0;
		bool bWasTab = false;
		bool bWasText = false;
		bool bDragged = false;
		int32 Windows = -1;
		double ActedAt = -1.0;
		double SliderAt = 0.0;
		bool bEscape = false;
	};

	FUiSoundsState& UiSoundsState()
	{
		static FUiSoundsState State;
		return State;
	}

	bool UiSoundsIsTab(ImGuiContext& G, ImGuiID Id)
	{
		for (int N = 0; N < G.TabBars.GetMapSize(); ++N)
		{
			const ImGuiTabBar* Bar = G.TabBars.TryGetMapData(N);
			if (!Bar || Bar->CurrFrameVisible < G.FrameCount - 1)
			{
				continue;
			}
			for (const ImGuiTabItem& Tab : Bar->Tabs)
			{
				if (Tab.ID == Id)
				{
					return true;
				}
			}
		}
		return false;
	}

	/** Windows up now that are big enough to be a page rather than a read-out. */
	int32 UiSoundsPages(const ImGuiContext& G)
	{
		const float Least = G.IO.DisplaySize.x * G.IO.DisplaySize.y * UiSoundsWindowShare;
		int32 Pages = 0;
		for (const ImGuiWindow* Window : G.Windows)
		{
			const bool bPage = Window->Active && !Window->Hidden && Window->RootWindow == Window && (Window->Flags & (ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_NoInputs)) == 0;
			Pages += bPage && Window->Size.x * Window->Size.y >= Least ? 1 : 0;
		}
		return Pages;
	}

	void UiSoundsWatch(ImGuiContext* Context, ImGuiContextHook*)
	{
		ImGuiContext& G = *Context;
		FUiSoundsState& S = UiSoundsState();
		const double Now = FPlatformTime::Seconds();
		const ImGuiID Active = G.ActiveId;
		const bool bEdited = G.ActiveIdHasBeenEditedThisFrame;
		const bool bMouseUp = G.IO.MouseReleased[0];
		const bool bEscape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
		if (G.IO.MouseClicked[0] || bMouseUp || bEscape || G.IO.InputQueueCharacters.Size > 0)
		{
			S.ActedAt = Now;
			S.bEscape = bEscape;
		}

		if (Active != 0 && Active != S.WasActive)
		{
			// Pressed: a tab answers at once, the rest when let go. A text field is no button, nor is a window being moved.
			S.bWasTab = UiSoundsIsTab(G, Active);
			S.bWasText = G.InputTextState.ID == Active || (G.ActiveIdWindow && G.ActiveIdWindow->MoveId == Active);
			if (S.bWasTab)
			{
				UiSounds::Say(TEXT("Ui_Tab"));
			}
		}
		else if (Active != 0 && bEdited && !S.bWasText && G.IO.MouseDown[0] && Now - S.SliderAt > UiSoundsSliderGap)
		{
			S.SliderAt = Now;
			UiSounds::Say(TEXT("Ui_Slider"));
		}
		if (S.WasActive != 0 && Active != S.WasActive && bMouseUp && !S.bWasTab && !S.bWasText && G.HoveredId == S.WasActive && !G.DragDropActive)
		{
			UiSounds::Say(bEdited ? TEXT("Ui_Toggle") : TEXT("Ui_Click"));  // a tick box edits its value as it is clicked
		}
		if (G.IO.MouseClicked[0] && G.HoveredIdIsDisabled)
		{
			UiSounds::Say(TEXT("Ui_Deny"));
		}

		// Things dragged from place to place: the bag, the stores.
		if (G.DragDropActive != S.bDragged)
		{
			UiSounds::Say(G.DragDropActive ? TEXT("Ui_ItemLift") : TEXT("Ui_ItemDrop"));
			S.bDragged = G.DragDropActive;
		}

		const int32 Pages = UiSoundsPages(G);
		if (S.Windows >= 0 && Pages != S.Windows && Now - S.ActedAt < UiSoundsActed)
		{
			UiSounds::Say(Pages > S.Windows ? TEXT("Ui_Open") : S.bEscape ? TEXT("Ui_Back") : TEXT("Ui_Close"));
		}
		S.Windows = Pages;
		S.WasActive = Active;
	}
}

void UiSounds::Install()
{
	ImGuiContext* Context = ImGui::GetCurrentContext();
	if (!Context)
	{
		return;
	}
	for (const ImGuiContextHook& Hook : Context->Hooks)
	{
		if (Hook.Owner == UiSoundsOwner)
		{
			return;
		}
	}
	ImGuiContextHook Hook;
	Hook.Type = ImGuiContextHookType_EndFramePre;
	Hook.Owner = UiSoundsOwner;
	Hook.Callback = &UiSoundsWatch;
	ImGui::AddContextHook(Context, &Hook);
}

void UiSounds::Say(const TCHAR* Cue)
{
	if (GUiSoundsOn.GetValueOnGameThread() == 0)
	{
		return;
	}
	FUiSoundsState& S = UiSoundsState();
	const double Now = FPlatformTime::Seconds();
	double& Last = S.Last.FindOrAdd(Cue, -1.0);
	if (Now - Last < UiSoundsSameGap || S.Due.Num() >= 6)
	{
		return;
	}
	Last = Now;
	S.Due.Add(Cue);
}

TArray<FString> UiSounds::Take()
{
	TArray<FString> Out;
	Swap(Out, UiSoundsState().Due);
	return Out;
}
