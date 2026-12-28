#include "HudOneWindow.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

#include "HudDrawSplit.h"

namespace
{
	TAutoConsoleVariable<int32> GHudOneWindow(
		TEXT("UI.OneWindow"), 1, TEXT("1 draws every panel in the game's own window; 0 lets a panel past the edge be a window of its own (slow, as before 2026-12-25)."), ECVF_Default);
	TAutoConsoleVariable<int32> GHudDrawSplit(
		TEXT("UI.SplitDraws"), 1, TEXT("1 hands the interface's points over once; 0 copies them for every draw command, as before 2026-12-25."), ECVF_Default);

	ImGuiContext* HudHookedContext = nullptr;
	HudOneWindow::FDrawn HudLastDrawn;

	FHudDrawSplit& HudSplitter()
	{
		// Never freed: it lives as long as the game's ImGui does, and goes with the process.
		static FHudDrawSplit* Splitter = new FHudDrawSplit();
		return *Splitter;
	}

	void HudCountDrawn(const ImDrawData& Data, HudOneWindow::FDrawn& Out)
	{
		Out = HudOneWindow::FDrawn();
		Out.Points = Data.TotalVtxCount;
		for (const ImDrawList* List : Data.CmdLists)
		{
			Out.Commands += List->CmdBuffer.Size;
			for (const ImDrawCmd& Command : List->CmdBuffer)
			{
				Out.PointsHandedOld += List->VtxBuffer.Size - static_cast<int32>(Command.VtxOffset);
			}
		}
		Out.PointsHanded = static_cast<int32>(FMath::Min<int64>(Out.PointsHandedOld, MAX_int32));
	}

	/** ImGui has made the frame's lists and the plugin has not taken them yet. */
	void HudAfterRender(ImGuiContext* Context, ImGuiContextHook*)
	{
		ImDrawData* Data = Context == ImGui::GetCurrentContext() ? ImGui::GetDrawData() : nullptr;
		if (!Data || !Data->Valid)
		{
			return;
		}
		HudCountDrawn(*Data, HudLastDrawn);
		if (GHudDrawSplit.GetValueOnGameThread() != 0)
		{
			HudSplitter().Split(*Data);
			HudLastDrawn.PointsHanded = Data->TotalVtxCount;
		}
	}
}

namespace HudOneWindow
{
	void EveryFrame()
	{
		// Only once the game's window stands: the context made here is the one every panel then uses.
		UGameViewportClient* Viewport = GEngine && !IsRunningCommandlet() && FSlateApplication::IsInitialized() ? GEngine->GameViewport : nullptr;
		if (!Viewport || !Viewport->GetWindow().IsValid() || !Viewport->GetGameViewportWidget().IsValid())
		{
			return;
		}
		const ImGui::FScopedContext ScopedContext;
		// Not its operator bool: that also asks for a frame being drawn, which may start only after this.
		if (!ScopedContext.IsValid())
		{
			return;
		}
		ImGuiIO& IO = ImGui::GetIO();
		if (GHudOneWindow.GetValueOnGameThread() != 0)
		{
			IO.ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;
		}
		else if (ImGui::GetFrameCount() > 1)  // ImGui refuses a change of this kind in its first frame
		{
			IO.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
		}
		if (HudHookedContext != ImGui::GetCurrentContext())
		{
			HudHookedContext = ImGui::GetCurrentContext();
			ImGuiContextHook Hook;
			Hook.Type = ImGuiContextHookType_RenderPost;
			Hook.Callback = &HudAfterRender;
			ImGui::AddContextHook(HudHookedContext, &Hook);
		}
	}

	int32 ExtraWindows()
	{
		const ImGui::FScopedContext ScopedContext;
		int32 Extra = 0;
		if (ScopedContext.IsValid())
		{
			for (const ImGuiViewport* Viewport : ImGui::GetPlatformIO().Viewports)
			{
				Extra += Viewport != ImGui::GetMainViewport() ? 1 : 0;
			}
		}
		return Extra;
	}

	FDrawn LastDrawn()
	{
		return HudLastDrawn;
	}
}
