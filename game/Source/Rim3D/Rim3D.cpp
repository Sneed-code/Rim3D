#include "Modules/ModuleManager.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Misc/CoreDelegates.h"
#include "UObject/UObjectGlobals.h"
#include "Layout/Children.h"
#include "Layout/Visibility.h"
#include "Widgets/SWidget.h"
#include "Widgets/SWindow.h"

#include "FrameCost.h"
#include "HudOneWindow.h"
#include "WorkPool.h"

// The game module. Beyond loading it starts the frame cost readout (FrameCost.h), keeps the interface inside the game's own
// window (HudOneWindow.h), and keeps Dear ImGui from painting a stale frame across a map change:
//
// The ImGui plugin's overlay paints the draw list of the PREVIOUS engine frame (its context renders at
// OnEndFrame, Slate paints earlier in the next frame). That list holds raw UTexture pointers: mugshots, item
// icons and tile icons, all render targets owned by world subsystems. Going back to the title (or backing out of
// the colony screen) loads a map: the old world and those render targets are garbage collected, then Slate paints
// the old list and SImGuiOverlay::OnPaint reads freed textures (EXCEPTION_ACCESS_VIOLATION, SImGuiOverlay.cpp:388).
// Fix: collapse the overlay from PreLoadMap until the new world has rendered a fresh ImGui frame.
class FRim3DGameModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FCoreUObjectDelegates::PreLoadMap.AddRaw(this, &FRim3DGameModule::OnPreLoadMap);
		FCoreUObjectDelegates::PostLoadMapWithWorld.AddRaw(this, &FRim3DGameModule::OnPostLoadMap);
		FCoreDelegates::OnBeginFrame.AddRaw(this, &FRim3DGameModule::OnBeginFrame);
		FrameCost::Startup();
	}

	virtual void ShutdownModule() override
	{
		FCoreUObjectDelegates::PreLoadMap.RemoveAll(this);
		FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
		FCoreDelegates::OnBeginFrame.RemoveAll(this);
		FrameCost::Shutdown();
		RimWork::Shutdown();
	}

private:
	static void ImGuiGuardCollect(const TSharedRef<SWidget>& Widget, TArray<TWeakPtr<SWidget>>& Out, int32 Depth)
	{
		static const FName OverlayType(TEXT("SImGuiOverlay"));
		if (Widget->GetType() == OverlayType)
		{
			Out.Add(Widget);
			return;
		}
		if (Depth > 64)
		{
			return;
		}
		FChildren* Children = Widget->GetChildren();
		if (!Children)
		{
			return;
		}
		for (int32 Index = 0; Index < Children->Num(); ++Index)
		{
			ImGuiGuardCollect(Children->GetChildAt(Index), Out, Depth + 1);
		}
	}

	void OnPreLoadMap(const FString& /*MapName*/)
	{
		bLoading = true;
		FramesSinceLoad = 0;
		Hidden.Reset();
		UGameViewportClient* Viewport = GEngine ? GEngine->GameViewport : nullptr;
		const TSharedPtr<SWindow> Window = Viewport ? Viewport->GetWindow() : nullptr;
		if (!Window.IsValid())
		{
			return;
		}
		TArray<TWeakPtr<SWidget>> Found;
		ImGuiGuardCollect(Window.ToSharedRef(), Found, 0);
		for (const TWeakPtr<SWidget>& Weak : Found)
		{
			if (const TSharedPtr<SWidget> Overlay = Weak.Pin())
			{
				// SImGuiOverlay sets itself HitTestInvisible; restore exactly what it had.
				Hidden.Add({Weak, Overlay->GetVisibility()});
				Overlay->SetVisibility(EVisibility::Collapsed);
			}
		}
	}

	void OnPostLoadMap(UWorld* /*World*/)
	{
		bLoading = false;
		FramesSinceLoad = 0;
	}

	void OnBeginFrame()
	{
		HudOneWindow::EveryFrame();
		if (bLoading || Hidden.Num() == 0)
		{
			return;
		}
		// Two frame starts after the load: at least one ImGui EndFrame has replaced the stale draw list.
		if (++FramesSinceLoad < 2)
		{
			return;
		}
		for (const FHiddenOverlay& Entry : Hidden)
		{
			if (const TSharedPtr<SWidget> Overlay = Entry.Widget.Pin())
			{
				Overlay->SetVisibility(Entry.Visibility);
			}
		}
		Hidden.Reset();
	}

	struct FHiddenOverlay
	{
		TWeakPtr<SWidget> Widget;
		EVisibility Visibility;
	};
	TArray<FHiddenOverlay> Hidden;
	bool bLoading = false;
	int32 FramesSinceLoad = 0;
};

IMPLEMENT_PRIMARY_GAME_MODULE(FRim3DGameModule, Rim3D, "Rim3D");
