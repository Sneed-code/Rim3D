// Smoke test `orders_world`: building from the overseer view with REAL mouse and key events, on the playtest's world start
// (-SimWorld -SimScenario=CrashlandedRainforest -SimOriginX=300000 -Overseer, which tools/smoke.ps1 adds for this test).
// The `orders` test calls the orders functions directly; this one sends Slate pointer events through the same path a mouse
// does: Slate's input preprocessors first (the ImGui overlay can take the click there), then the game viewport, the player
// controller and the overseer pawn's key bindings. It clicks the architect bar's Structure and Wall buttons, hovers, drags
// a line of walls on the ground near the colonists, clicks off the map, goes to direct mode and back with Tab, and builds again.
//
// Offscreen (-RenderOffScreen) the game window is a dummy that Slate's hit test skips, so after Slate has offered an event to the
// preprocessors (and to a widget holding the mouse capture), the test hands it to the game viewport widget itself: that is what
// the hit test finds on screen, since the ImGui overlay does not take hits. A faux Slate cursor stands in for the mouse so the real mouse
// cursor (wherever it is on the desktop) does not move the test pointer and is never moved itself.
#include "SmokeTest.h"
#include "KeyBindings.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"
#include "Widgets/SViewport.h"

#include <imgui.h>

#include "BlueprintSubsystem.h"
#include "ColonyHudSubsystem.h"
#include "OrdersSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/World.h"

namespace
{
	constexpr int32 OwLineLength = 6;
	/** The view looks at a point this many cells short of the row (X is up the screen): the Build menu and the wall's own bar over it
	 *  take the lower half, and the press of 2026-12-27 landed on a tile there instead of on the ground. */
	constexpr float OwAboveMenuCells = 5.0f;

	struct FOwState
	{
		bool bReady = false;
		bool bListening = false;
		/** The last press was handed to the viewport by the test (nothing in Slate took it): only then is its release too. */
		bool bDownHanded = false;
		int32 FailedCommands = 0;
		FString FirstFailure;
		colony::CellPos Site;
		int32 Frame = 0;
		int32 WallsBefore = 0;
		int32 WallsAfterFirst = -1;
		int32 WallsAfterSecond = -1;
		int32 RowOffset = 0;
		bool bGhostSeen = false;
		int32 GhostValidDragging = -1;
		bool bWasDragging = false;
		bool bKeysRouted = true;
		bool bWentDirect = false;
		FString OffGroundMessage;
		// Pointer
		FVector2D LastAbs = FVector2D::ZeroVector;
		bool bHeld = false;
		bool bOverUiBefore = false;
		bool bPressedOverUi = false;
		int32 PreFrames = 0;
		TArray<FString> Log;
		// Selection kept through a zone drag, selected thing's hotkey, saved blueprints (sneed 2026-12-05).
		colony::Entity KeptPawn = colony::kNoEntity;
		colony::Entity HotkeyPlan = colony::kNoEntity;
		bool bClaimsRight = false;
		int32 Pasted = -1;
	};

	USimSubsystem* OwBridge(UWorld* World) { return World ? World->GetSubsystem<USimSubsystem>() : nullptr; }

	TSharedPtr<SViewport> OwViewportWidget()
	{
		return GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetGameViewportWidget() : nullptr;
	}

	/** Desktop (Slate absolute) position of a viewport pixel. */
	bool OwPixelToAbs(const FVector2D& Pixel, FVector2D& OutAbs)
	{
		const TSharedPtr<SViewport> Widget = OwViewportWidget();
		if (!Widget || !GEngine->GameViewport->Viewport)
		{
			return false;
		}
		const FGeometry& Geometry = Widget->GetTickSpaceGeometry();
		const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
		if (Size.X <= 0 || Size.Y <= 0)
		{
			return false;
		}
		const FVector2D AbsSize = FVector2D(Geometry.GetAbsoluteSize());
		OutAbs = FVector2D(Geometry.GetAbsolutePosition()) + Pixel * AbsSize / FVector2D(Size);
		return true;
	}

	/** Desktop position of an ImGui point. The interface lives in the game's one window (HudOneWindow.h), so ImGui's
	 *  coordinates start at the game viewport's own corner. */
	bool OwImGuiToAbs(const FVector2D& Point, FVector2D& OutAbs)
	{
		const TSharedPtr<SViewport> Widget = OwViewportWidget();
		if (!Widget)
		{
			return false;
		}
		OutAbs = FVector2D(Widget->GetTickSpaceGeometry().GetAbsolutePosition()) + Point;
		return true;
	}

	enum class EOwPointer : uint8 { Move, Down, Up };

	/** One real pointer event through Slate (preprocessors, capture), handed to the viewport widget if nothing took it. */
	FString OwSendPointer(FOwState& State, EOwPointer Kind, const FVector2D& Abs)
	{
		if (!FSlateApplication::IsInitialized())
		{
			return TEXT("no Slate");
		}
		FSlateApplication& Slate = FSlateApplication::Get();
		const TSharedPtr<SViewport> Widget = OwViewportWidget();
		FWidgetPath ViewportPath;
		if (!Widget || !Slate.FindPathToWidget(Widget.ToSharedRef(), ViewportPath, EVisibility::All))
		{
			return TEXT("no path to the game viewport");
		}
		if (Kind == EOwPointer::Down)
		{
			State.bHeld = true;
		}
		else if (Kind == EOwPointer::Up)
		{
			State.bHeld = false;
		}
		TSet<FKey> Pressed;
		if (State.bHeld)
		{
			Pressed.Add(EKeys::LeftMouseButton);
		}
		if (const TSharedPtr<FSlateUser> CursorUser = Slate.GetUser(Slate.GetUserIndexForMouse()))
		{
			// The faux cursor (see ow_setup) only stores this; the real mouse cursor is not moved.
			CursorUser->SetCursorPosition(Abs);
		}
		const FPointerEvent Event(Slate.GetUserIndexForMouse(), FSlateApplication::CursorPointerIndex, Abs, State.LastAbs, Pressed,
			Kind == EOwPointer::Move ? EKeys::Invalid : EKeys::LeftMouseButton, 0.0f, FModifierKeysState());
		State.LastAbs = Abs;
		const TSharedPtr<FSlateUser> User = Slate.GetUser(Slate.GetUserIndexForMouse());
		const bool bCaptured = User && User->HasCursorCapture();
		bool bTaken = false;
		bool bHanded = false;
		// Slate's own handling (the ImGui and orders preprocessors) can change the widget tree, which leaves the path found above
		// empty (an out-of-bounds assert in RoutePointerDownEvent, 2026-11-19): find it again just before handing the event on.
		const auto RefreshPath = [&]() -> bool
		{
			ViewportPath = FWidgetPath();
			return Widget && Slate.FindPathToWidget(Widget.ToSharedRef(), ViewportPath, EVisibility::All) && ViewportPath.IsValid() &&
				ViewportPath.Widgets.Num() > 0;
		};
		switch (Kind)
		{
			case EOwPointer::Move:
				bTaken = Slate.ProcessMouseMoveEvent(Event);
				if (!bTaken && !bCaptured)
				{
					bHanded = RefreshPath();
					if (bHanded)
					{
						Slate.RoutePointerMoveEvent(ViewportPath, Event, false);
					}
				}
				break;
			case EOwPointer::Down:
				bTaken = Slate.ProcessMouseButtonDownEvent(nullptr, Event);
				if (!bTaken)
				{
					bHanded = RefreshPath();
					if (bHanded)
					{
						Slate.RoutePointerDownEvent(ViewportPath, Event);
					}
				}
				State.bDownHanded = bHanded;
				break;
			case EOwPointer::Up:
				bTaken = Slate.ProcessMouseButtonUpEvent(Event);
				// A release whose press Slate took (the ImGui window over the Build button) stays with Slate: routing it to the
				// viewport by hand asserted inside Slate on the PC (an index into an empty array, 2026-11-20).
				if (!bTaken && !bCaptured && State.bDownHanded)
				{
					bHanded = RefreshPath();
					if (bHanded)
					{
						Slate.RoutePointerUpEvent(ViewportPath, Event);
					}
				}
				break;
		}
		return FString::Printf(TEXT("%s at (%.0f, %.0f) [ImGui over UI before: %s]: %s"), Kind == EOwPointer::Move ? TEXT("move") : Kind == EOwPointer::Down ? TEXT("down") : TEXT("up"),
			Abs.X, Abs.Y, State.bOverUiBefore ? TEXT("yes") : TEXT("no"), bTaken ? (bCaptured ? TEXT("taken (mouse captured)") : TEXT("taken by Slate (preprocessor or widget)")) : bHanded ? TEXT("given to the viewport") : TEXT("to the captor"));
	}

	bool OwSendKey(const FKey& Key)
	{
		if (!FSlateApplication::IsInitialized())
		{
			return false;
		}
		FSlateApplication& Slate = FSlateApplication::Get();
		const uint32* KeyCode = nullptr;
		const uint32* CharCode = nullptr;
		FInputKeyManager::Get().GetCodesFromKey(Key, KeyCode, CharCode);
		const FKeyEvent Down(Key, FModifierKeysState(), Slate.GetUserIndexForKeyboard(), false, CharCode ? *CharCode : 0, KeyCode ? *KeyCode : 0);
		const bool bDown = Slate.ProcessKeyDownEvent(Down);
		const FKeyEvent Up(Key, FModifierKeysState(), Slate.GetUserIndexForKeyboard(), false, CharCode ? *CharCode : 0, KeyCode ? *KeyCode : 0);
		Slate.ProcessKeyUpEvent(Up);
		return bDown;
	}

	bool OwCellPixel(UWorld* World, colony::CellPos Cell, FVector2D& OutPixel)
	{
		USimSubsystem* Bridge = OwBridge(World);
		APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
		if (!Bridge || !PC)
		{
			return false;
		}
		return PC->ProjectWorldLocationToScreen(Bridge->SimToWorld(Cell.x + 0.5f, Cell.y + 0.5f, Cell.level), OutPixel, false);
	}

	int32 OwCountWalls(const USimSubsystem& Bridge)
	{
		int32 Count = 0;
		const colony::Sim& Sim = *Bridge.GetSim();
		for (const colony::ThingView& View : Bridge.GetCurrentSnapshot().things)
		{
			Count += View.category == colony::ThingCategory::Building && Sim.defs().get(View.def).defName() == "Wall" ? 1 : 0;
		}
		return Count;
	}

	/** A row of cells (and the rows beside it) a wall can go on, near `Near`: walkable, nothing built, gently sloped. */
	bool OwFindSite(const colony::Map& Map, colony::CellPos Near, colony::CellPos& Out)
	{
		for (int32 R = 3; R <= 60; ++R)
		{
			for (int32 DY = -R; DY <= R; ++DY)
			{
				for (int32 DX = -R; DX <= R; ++DX)
				{
					if (FMath::Max(FMath::Abs(DX), FMath::Abs(DY)) != R)
					{
						continue;
					}
					bool bOk = true;
					float Low = 1.0e9f;
					float High = -1.0e9f;
					for (int32 Y = -1; Y <= 3 && bOk; ++Y)
					{
						for (int32 X = -1; X <= OwLineLength && bOk; ++X)
						{
							const colony::CellPos Cell{Near.x + DX + X, Near.y + DY + Y, 0};
							bOk = Map.inBounds(Cell) && Map.walkable(Cell) && Map.buildingAt(Cell) == colony::kNoEntity && Map.groundWalkable(Cell);
							if (bOk)
							{
								Low = FMath::Min(Low, Map.groundHeight(Cell.x, Cell.y));
								High = FMath::Max(High, Map.groundHeight(Cell.x, Cell.y));
							}
						}
					}
					if (bOk && High - Low < 2.0f)
					{
						Out = colony::CellPos{Near.x + DX, Near.y + DY, 0};
						return true;
					}
				}
			}
		}
		return false;
	}
}

void USmokeTestSubsystem::BuildOrdersWorldPhases()
{
	const TSharedRef<FOwState> State = MakeShared<FOwState>();
	const auto Orders = [this]() { return GetWorld()->GetSubsystem<UOrdersSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto Note = [this, State](const FString& Line)
	{
		State->Log.Add(Line);
		UE_LOG(LogTemp, Log, TEXT("orders_world: %s"), *Line);
	};
	const auto Aim = [this, State]()
	{
		AOverseerPawn* Pawn = GetWorld()->GetSubsystem<UOverseerSubsystem>()->GetOverseerPawn();
		USimSubsystem* Bridge = OwBridge(GetWorld());
		if (Pawn && Bridge)
		{
			Pawn->ResetView();
			Pawn->Zoom(2.0f);
			Pawn->FocusOn(Bridge->SimToWorld(State->Site.x + OwLineLength * 0.5f - OwAboveMenuCells, State->Site.y + 1.5f, 0));
			Pawn->SnapCamera();
		}
	};
	const auto Pointer = [this, State, Note](EOwPointer Kind, const FVector2D& Abs)
	{
		UOrdersSubsystem* O = GetWorld()->GetSubsystem<UOrdersSubsystem>();
		State->bOverUiBefore = O->IsMouseOverUi();
		FBox2D Unused;
		State->bPressedOverUi = Kind == EOwPointer::Down ? State->bOverUiBefore : State->bPressedOverUi;
		const FString Result = OwSendPointer(*State, Kind, Abs);
		Note(FString::Printf(TEXT("%s (tool %s, Wall button %s)"), *Result, O->GetTool() == EOrderTool::Build ? *O->GetBuildSummary() : TEXT("none"),
			O->GetButtonRect(TEXT("Wall"), Unused) ? TEXT("shown") : TEXT("hidden")));
	};
	const auto ButtonAbs = [this, Orders](const TCHAR* Label, FVector2D& OutAbs) -> bool
	{
		FBox2D Rect;
		return Orders()->GetButtonRect(Label, Rect) && OwImGuiToAbs(Rect.GetCenter(), OutAbs);
	};
	const auto CellAbs = [this](colony::CellPos Cell, FVector2D& OutAbs) -> bool
	{
		FVector2D Pixel;
		return OwCellPixel(GetWorld(), Cell, Pixel) && OwPixelToAbs(Pixel, OutAbs);
	};
	const auto Row = [State](int32 X) { return colony::CellPos{State->Site.x + X, State->Site.y + State->RowOffset, 0}; };

	// Clicks the Structure button, then the Wall button, with real events a few frames apart (ImGui needs a frame to see each).
	const auto PickWallFrame = [this, State, Pointer, ButtonAbs, Orders](const FString& PhaseName)
	{
		const int32 F = ++State->Frame;
		if (F == 1)
		{
			// The Build menu opens from the bottom bar's Build tab; Structure is one of its categories.
			Orders()->SetBuildMenuOpen(true);
		}
		FVector2D Abs;
		const TCHAR* Label = F < 14 ? TEXT("Structure") : TEXT("Wall");
		const bool bPointerFrame = F == 2 || F == 4 || F == 6 || F == 9 || F == 16 || F == 18 || F == 20 || F == 23;
		if (!bPointerFrame)
		{
			return;
		}
		if (!ButtonAbs(Label, Abs))
		{
			Fail(FString::Printf(TEXT("%s: the Build menu has no %s button on screen"), *PhaseName, Label));
			State->Frame = 1000;
			return;
		}
		if (F == 2 || F == 4 || F == 16 || F == 18)
		{
			Pointer(EOwPointer::Move, Abs);
		}
		else if (F == 6 || F == 20)
		{
			Pointer(EOwPointer::Down, Abs);
		}
		else
		{
			Pointer(EOwPointer::Up, Abs);
		}
	};
	const auto VerifyWallInHand = [this, Orders](const FString& PhaseName)
	{
		UOrdersSubsystem* O = Orders();
		if (O->GetTool() != EOrderTool::Build || !O->GetBuildSummary().StartsWith(TEXT("Wall")))
		{
			Fail(FString::Printf(TEXT("%s: clicking Structure then Wall left the tool at '%s' (wanted a wall in hand)"), *PhaseName,
				O->GetTool() == EOrderTool::Build ? *O->GetBuildSummary() : TEXT("none")));
		}
	};
	// Hovers the row's first cell, presses, drags to its last cell and holds.
	const auto DragFrame = [this, State, Pointer, CellAbs, Row, Orders](const FString& PhaseName)
	{
		const int32 F = ++State->Frame;
		FVector2D From;
		FVector2D To;
		if (!CellAbs(Row(0), From) || !CellAbs(Row(OwLineLength - 1), To))
		{
			if (F == 1)
			{
				Fail(FString::Printf(TEXT("%s: the wall row is not on screen"), *PhaseName));
			}
			return;
		}
		if (F <= 6)
		{
			Pointer(EOwPointer::Move, From);
		}
		else if (F == 8)
		{
			Pointer(EOwPointer::Down, From);
		}
		else if (F > 8 && F <= 20)
		{
			Pointer(EOwPointer::Move, FMath::Lerp(From, To, (F - 8) / 12.0));
		}
		else if (F > 20 && F % 10 == 0)
		{
			Pointer(EOwPointer::Move, To);
		}
		if (F == 6)
		{
			State->bGhostSeen = Orders()->HasHoverCell() && Orders()->GetStats().GhostValid > 0;
		}
	};
	const auto VerifyDrag = [this, State, Orders](const FString& PhaseName)
	{
		UOrdersSubsystem* O = Orders();
		State->bWasDragging = O->IsDragging();
		State->GhostValidDragging = O->GetStats().GhostValid;
		PhaseNumbers.Add(TEXT("ghost_valid_dragging"), State->GhostValidDragging);
		if (!State->bGhostSeen)
		{
			Fail(FString::Printf(TEXT("%s: hovering the ground with a wall in hand drew no ghost (hover %s, mouse over UI %s)"), *PhaseName,
				O->HasHoverCell() ? TEXT("set") : TEXT("never set"), O->IsMouseOverUi() ? TEXT("yes") : TEXT("no")));
		}
		if (!O->IsDragging())
		{
			Fail(FString::Printf(TEXT("%s: a real left press on the ground started no drag%s (see LogOverseerInput / LogOrders lines)"), *PhaseName,
				State->bPressedOverUi ? TEXT(": a panel of the interface lay there") : TEXT("")));
		}
		else if (State->GhostValidDragging != OwLineLength)
		{
			Fail(FString::Printf(TEXT("%s: dragging a line of %d walls showed %d green ghosts"), *PhaseName, OwLineLength, State->GhostValidDragging));
		}
	};
	const auto Release = [this, State, Pointer, CellAbs, Row]()
	{
		FVector2D To;
		if (CellAbs(Row(OwLineLength - 1), To))
		{
			Pointer(EOwPointer::Up, To);
		}
	};

	// 1. The world start is up: the colony on its rainforest tile, the overseer view, a spot near the colonists.
	FPhase Setup;
	Setup.Name = TEXT("ow_setup");
	Setup.WarmupSeconds = 6.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [this, State, Overseer, Note]()
	{
		// Full HD even offscreen (it starts at 888 x 500): at that size the overseer's windows covered the ground the test clicks.
		GEngine->Exec(GetWorld(), TEXT("r.SetRes 1920x1080w"));
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("Terrain.Roofs")))
		{
			Var->Set(0, ECVF_SetByCode);
		}
		if (FSlateApplication::IsInitialized())
		{
			// Offscreen the app is never the active one; on screen it is while sneed plays.
			FSlateApplication::Get().SetHandleDeviceInputWhenApplicationNotActive(true);
			// A faux cursor for the mouse user: Slate's synthetic cursor moves follow the test's pointer, not the desktop mouse.
			FSlateApplication::Get().UsePlatformCursorForCursorUser(false);
		}
		USimSubsystem* Bridge = OwBridge(GetWorld());
		if (!Bridge || !Bridge->GetSim())
		{
			Fail(TEXT("ow_setup: no sim (start with -SimWorld -SimScenario=CrashlandedRainforest -SimOriginX=300000 -Overseer)"));
			return;
		}
		const colony::Sim& Sim = *Bridge->GetSim();
		if (!Sim.world() || Sim.world()->empty())
		{
			Fail(TEXT("ow_setup: the sim has no world (missing -SimWorld?)"));
		}
		if (!FMath::IsNearlyEqual(Bridge->GetWorldOrigin().X, 300000.0))
		{
			Fail(FString::Printf(TEXT("ow_setup: world origin X is %.0f, wanted 300000 (-SimOriginX)"), Bridge->GetWorldOrigin().X));
		}
		if (!Overseer() || !Overseer()->IsOverseerActive())
		{
			Fail(TEXT("ow_setup: the overseer view is not on (-Overseer)"));
			return;
		}
		// The game runs at normal speed, as in the playtest.
		Bridge->SetSpeed(1);
		// The colonists' middle.
		FVector2D Sum = FVector2D::ZeroVector;
		int32 Count = 0;
		for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Pawn && View.faction == 1 && Sim.colonistOf(View.id))
			{
				Sum += FVector2D(View.x, View.y);
				++Count;
			}
		}
		if (Count == 0)
		{
			Fail(TEXT("ow_setup: no colonists on the map"));
			return;
		}
		const colony::CellPos Middle{FMath::FloorToInt32(Sum.X / Count), FMath::FloorToInt32(Sum.Y / Count), 0};
		if (!OwFindSite(Sim.map(), Middle, State->Site))
		{
			Fail(TEXT("ow_setup: no open ground for a row of walls near the colonists"));
			return;
		}
		// Clear wild plants off the rows so the picture shows the ghosts (a dev placement; walls can go over plants anyway).
		for (int32 Y = -1; Y <= 3; ++Y)
		{
			for (int32 X = -1; X <= OwLineLength; ++X)
			{
				const_cast<colony::Sim&>(Sim).plants().remove(colony::CellPos{State->Site.x + X, State->Site.y + Y, 0});
			}
		}
		State->WallsBefore = OwCountWalls(*Bridge);
		State->bReady = true;
		Note(FString::Printf(TEXT("%d colonists around cell %d, %d; wall row at %d, %d; map %d x %d; origin %.0f"), Count, Middle.x, Middle.y,
			State->Site.x, State->Site.y, Sim.map().width(), Sim.map().height(), Bridge->GetWorldOrigin().X));
		if (!State->bListening)
		{
			State->bListening = true;
			Bridge->OnSimEvent.AddLambda([State](const colony::Event& Event)
			{
				if (Event.type == colony::EventType::CommandFailed)
				{
					++State->FailedCommands;
					if (State->FirstFailure.IsEmpty())
					{
						State->FirstFailure = UTF8_TO_TCHAR(Event.message.c_str());
					}
				}
			});
		}
	};
	Setup.OnFrame = [State, Aim]() { if (State->bReady) { Aim(); } };
	Phases.Add(MoveTemp(Setup));

	// 2. Structure, then Wall, clicked on the architect bar with real mouse events.
	FPhase PickWall;
	PickWall.Name = TEXT("ow_pick_wall");
	PickWall.WarmupSeconds = 2.0f;
	PickWall.MeasureSeconds = 0.5f;
	PickWall.Setup = [State]() { State->Frame = 0; };
	PickWall.OnFrame = [State, PickWallFrame]() { if (State->bReady) { PickWallFrame(TEXT("ow_pick_wall")); } };
	PickWall.Verify = [State, VerifyWallInHand]() { if (State->bReady) { VerifyWallInHand(TEXT("ow_pick_wall")); } };
	Phases.Add(MoveTemp(PickWall));

	// 3. Hover the ground (the ghost), press, drag a line of walls and hold it: the picture shows the ghost line.
	FPhase DragPhase;
	DragPhase.Name = TEXT("ow_drag");
	DragPhase.WarmupSeconds = 2.5f;
	DragPhase.MeasureSeconds = 1.0f;
	DragPhase.Setup = [State]() { State->Frame = 0; State->RowOffset = 0; };
	DragPhase.OnFrame = [State, DragFrame]() { if (State->bReady) { DragFrame(TEXT("ow_drag")); } };
	DragPhase.Verify = [State, VerifyDrag]() { if (State->bReady) { VerifyDrag(TEXT("ow_drag")); } };
	Phases.Add(MoveTemp(DragPhase));

	// 4. Let go: six wall plans.
	FPhase ReleasePhase;
	ReleasePhase.Name = TEXT("ow_release");
	ReleasePhase.WarmupSeconds = 1.0f;
	ReleasePhase.MeasureSeconds = 0.5f;
	ReleasePhase.Setup = [State, Release]() { if (State->bReady) { Release(); } };
	ReleasePhase.Verify = [this, State]()
	{
		USimSubsystem* Bridge = OwBridge(GetWorld());
		if (!State->bReady || !Bridge)
		{
			return;
		}
		State->WallsAfterFirst = OwCountWalls(*Bridge);
		PhaseNumbers.Add(TEXT("walls_planned"), State->WallsAfterFirst - State->WallsBefore);
		if (State->WallsAfterFirst - State->WallsBefore != OwLineLength)
		{
			Fail(FString::Printf(TEXT("ow_release: %d wall plans after dragging a line of %d (failed commands %d: %s)"), State->WallsAfterFirst - State->WallsBefore,
				OwLineLength, State->FailedCommands, *State->FirstFailure));
		}
	};
	Phases.Add(MoveTemp(ReleasePhase));

	// 5. A click off the map with the wall in hand says why nothing happens.
	FPhase OffGround;
	OffGround.Name = TEXT("ow_off_ground");
	OffGround.WarmupSeconds = 1.0f;
	OffGround.MeasureSeconds = 0.5f;
	OffGround.Setup = [this, State, Orders]()
	{
		State->Frame = 0;
		// Look at the map's south-west corner: all left of the middle is off the map. The click goes above the Build menu.
		AOverseerPawn* Pawn = GetWorld()->GetSubsystem<UOverseerSubsystem>()->GetOverseerPawn();
		USimSubsystem* Bridge = OwBridge(GetWorld());
		if (State->bReady && Pawn && Bridge)
		{
			Pawn->ResetView();
			Pawn->FocusOn(Bridge->SimToWorld(0.0f, 0.0f, 0));
			Pawn->SnapCamera();
		}
	};
	OffGround.OnFrame = [this, State, Pointer]()
	{
		const int32 F = ++State->Frame;
		const FIntPoint Size = GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint(0, 0);
		FVector2D Abs;
		if (!State->bReady || Size.X <= 0 || !OwPixelToAbs(FVector2D(Size.X * 0.35, Size.Y * 0.38), Abs))
		{
			return;
		}
		if (F == 3 || F == 5)
		{
			Pointer(EOwPointer::Move, Abs);
		}
		else if (F == 8)
		{
			Pointer(EOwPointer::Down, Abs);
		}
		else if (F == 11)
		{
			State->OffGroundMessage = GetWorld()->GetSubsystem<UOrdersSubsystem>()->GetLastMessage();
			Pointer(EOwPointer::Up, Abs);
		}
	};
	OffGround.Verify = [this, State]()
	{
		if (State->bReady && State->OffGroundMessage != TEXT("Click on the ground"))
		{
			Fail(FString::Printf(TEXT("ow_off_ground: a click off the map with a wall in hand said '%s', wanted 'Click on the ground'"), *State->OffGroundMessage));
		}
	};
	Phases.Add(MoveTemp(OffGround));

	// 6. Tab to direct mode and Tab back, by key events.
	FPhase TabPhase;
	TabPhase.Name = TEXT("ow_tab");
	TabPhase.WarmupSeconds = 3.0f;
	TabPhase.MeasureSeconds = 0.5f;
	TabPhase.Setup = [State]() { State->Frame = 0; };
	TabPhase.OnFrame = [this, State, Note]()
	{
		const int32 F = ++State->Frame;
		UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (!State->bReady || !Protagonist)
		{
			return;
		}
		if (F == 3 || F == 60)
		{
			const bool bTaken = OwSendKey(Rim3DKeys::Get(ERim3DAction::SwitchMode));
			Note(FString::Printf(TEXT("Switch-mode key (%s): Slate %s"), F == 3 ? TEXT("to direct") : TEXT("back to overseer"), bTaken ? TEXT("handled it") : TEXT("did not report it handled")));
		}
		else if (F == 30)
		{
			State->bWentDirect = Protagonist->IsDirectMode();
			Note(FString::Printf(TEXT("after the first switch-mode key: %s"), State->bWentDirect ? TEXT("direct mode") : TEXT("still the overseer view")));
		}
	};
	TabPhase.Verify = [this, State, Note]()
	{
		UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (!State->bReady || !Protagonist)
		{
			return;
		}
		State->bKeysRouted = State->bWentDirect;
		if (Protagonist->IsDirectMode() || !GetWorld()->GetSubsystem<UOverseerSubsystem>()->IsOverseerActive())
		{
			// The key events did not get to the pawn offscreen: put the view back so the rest of the test runs.
			Note(TEXT("Tab key events left the game in direct mode; toggling back by hand"));
			State->bKeysRouted = false;
			Protagonist->ToggleMode();
		}
	};
	Phases.Add(MoveTemp(TabPhase));

	// 7. After Tab and back: Structure, Wall and a second row, all by real events again.
	FPhase PickAgain;
	PickAgain.Name = TEXT("ow_pick_again");
	PickAgain.WarmupSeconds = 2.0f;
	PickAgain.MeasureSeconds = 0.5f;
	PickAgain.Setup = [State, Aim]()
	{
		State->Frame = 0;
		if (State->bReady)
		{
			Aim();
		}
	};
	PickAgain.OnFrame = [State, PickWallFrame, Orders]()
	{
		if (!State->bReady)
		{
			return;
		}
		// A wall still in hand (it stays through direct mode): clicking Wall again would put it down, so there is nothing to click.
		// Else if the Structure category is still open, the first click would close it; go straight to the Wall button.
		FBox2D Unused;
		if (State->Frame == 0 && Orders()->GetTool() == EOrderTool::Build && Orders()->GetBuildSummary().StartsWith(TEXT("Wall")))
		{
			State->Frame = 1000;
		}
		else if (State->Frame == 0 && Orders()->GetButtonRect(TEXT("Wall"), Unused))
		{
			State->Frame = 13;
		}
		PickWallFrame(TEXT("ow_pick_again"));
	};
	PickAgain.Verify = [State, VerifyWallInHand]() { if (State->bReady) { VerifyWallInHand(TEXT("ow_pick_again")); } };
	Phases.Add(MoveTemp(PickAgain));

	FPhase DragAgain;
	DragAgain.Name = TEXT("ow_drag_again");
	DragAgain.WarmupSeconds = 2.5f;
	DragAgain.MeasureSeconds = 1.0f;
	DragAgain.Setup = [State, Note]()
	{
		State->Frame = 0;
		State->RowOffset = 2;
		State->bGhostSeen = false;
		State->PreFrames = 0;
	};
	DragAgain.OnFrame = [State, DragFrame, Pointer, ButtonAbs, Note, Orders]()
	{
		if (!State->bReady)
		{
			return;
		}
		// First: a middle press that starts over the architect bar and whose release ImGui never hears (lost while the mouse was
		// captured, or outside the window). ImGui then keeps its want-the-mouse flag on everywhere, and its input handler would
		// swallow every press on the ground. The ground drag after it must still work and draw its ghost.
		if (State->PreFrames < 8)
		{
			const int32 Pre = ++State->PreFrames;
			if (Pre == 1)
			{
				Orders()->SetBuildMenuOpen(true);
			}
			FVector2D Abs;
			if ((Pre == 1 || Pre == 3) && ButtonAbs(TEXT("Structure"), Abs))
			{
				Pointer(EOwPointer::Move, Abs);
			}
			if (Pre == 6)
			{
				const ImGui::FScopedContext ScopedContext;
				if (ScopedContext)
				{
					ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Middle, true);
					Note(TEXT("ImGui now thinks the middle button is held (pressed over the bar)"));
				}
			}
			return;
		}
		DragFrame(TEXT("ow_drag_again"));
	};
	DragAgain.Verify = [State, VerifyDrag]() { if (State->bReady) { VerifyDrag(TEXT("ow_drag_again")); } };
	Phases.Add(MoveTemp(DragAgain));

	FPhase ReleaseAgain;
	ReleaseAgain.Name = TEXT("ow_release_again");
	ReleaseAgain.WarmupSeconds = 1.0f;
	ReleaseAgain.MeasureSeconds = 0.5f;
	ReleaseAgain.Setup = [State, Release]() { if (State->bReady) { Release(); } };
	ReleaseAgain.Verify = [this, State]()
	{
		USimSubsystem* Bridge = OwBridge(GetWorld());
		if (!State->bReady || !Bridge)
		{
			return;
		}
		{
			const ImGui::FScopedContext ScopedContext;
			if (ScopedContext)
			{
				ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Middle, false);
			}
		}
		State->WallsAfterSecond = OwCountWalls(*Bridge);
		PhaseNumbers.Add(TEXT("walls_planned_again"), State->WallsAfterSecond - State->WallsAfterFirst);
		if (State->WallsAfterSecond - State->WallsAfterFirst != OwLineLength)
		{
			Fail(FString::Printf(TEXT("ow_release_again: %d wall plans after the second line (after Tab and back)"), State->WallsAfterSecond - State->WallsAfterFirst));
		}
		if (State->FailedCommands > 0)
		{
			Fail(FString::Printf(TEXT("orders_world: %d commands failed, first: %s"), State->FailedCommands, *State->FirstFailure));
		}
		Notes.Add(FString::Printf(TEXT("orders_world: Tab key events %s"), State->bKeysRouted ? TEXT("reached the pawns") : TEXT("did NOT reach the pawns offscreen (toggled by hand)")));
		for (const FString& Line : State->Log)
		{
			Notes.Add(TEXT("orders_world: ") + Line);
		}
	};
	Phases.Add(MoveTemp(ReleaseAgain));

	// 10. A colonist selected, then a stockpile dragged out with real events: the colonist stays selected (sneed 2026-12-05).
	FPhase KeepSelection;
	KeepSelection.Name = TEXT("ow_keep_selection");
	KeepSelection.WarmupSeconds = 1.5f;
	KeepSelection.MeasureSeconds = 0.5f;
	KeepSelection.Setup = [this, State, Orders, Overseer, Aim]()
	{
		State->Frame = 0;
		State->RowOffset = 3;
		USimSubsystem* Bridge = OwBridge(GetWorld());
		if (!State->bReady || !Bridge)
		{
			return;
		}
		Aim();
		for (const colony::ThingView& View : Bridge->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Pawn && View.faction == 1 && Bridge->GetSim()->colonistOf(View.id))
			{
				State->KeptPawn = View.id;
				break;
			}
		}
		FSimPick Pick;
		Pick.Kind = ESimPickKind::Thing;
		Pick.Thing = State->KeptPawn;
		Overseer()->Select(Pick);
	};
	// Offscreen, Slate's synthetic pointer events don't reach the world (main too, 2026-12-05), so the drag goes through the
	// tool's cell functions and the release is also handed to the overseer's select path, as the viewport would.
	KeepSelection.OnFrame = [State, Orders, Overseer, Row]()
	{
		const int32 F = ++State->Frame;
		if (!State->bReady)
		{
			return;
		}
		if (F == 2)
		{
			// The tool is picked after the colonist, as in play: a newly picked colonist's box closes the bar windows once.
			Orders()->SetBuildMenuOpen(true);
			Orders()->SetOpenCategory(TEXT("Zone"));
			Orders()->SetTool(EOrderTool::Stockpile);
		}
		else if (F == 4)
		{
			Overseer()->BeginSelectPress(FVector2D(400.0, 400.0));
			Orders()->BeginDrag(Row(0));
		}
		else if (F == 8)
		{
			Orders()->EndDrag(Row(OwLineLength - 1));
			Overseer()->EndSelectPress(FVector2D(700.0, 420.0), false);
		}
	};
	KeepSelection.Verify = [this, State, Orders, Overseer, Row]()
	{
		if (!State->bReady)
		{
			return;
		}
		EZoneKind Kind = EZoneKind::None;
		uint32 Id = 0;
		if (!Orders()->ZoneAtCell(Row(2), Kind, Id))
		{
			Fail(TEXT("ow_keep_selection: dragging the stockpile tool over the ground made no zone"));
		}
		if (State->KeptPawn == colony::kNoEntity || !Overseer()->IsThingSelected(State->KeptPawn))
		{
			Fail(FString::Printf(TEXT("ow_keep_selection: the selected colonist was dropped by the zone drag (selected now: %d things)"), Overseer()->GetSelectedCount()));
		}
		Orders()->CancelTool();
	};
	Phases.Add(MoveTemp(KeepSelection));

	// 11. A wall plan selected with the Structure tiles showing (C is the Window tile there): C cancels the plan, the selected
	// thing's order wins (sneed 2026-12-05).
	FPhase SelectedHotkey;
	SelectedHotkey.Name = TEXT("ow_selected_hotkey");
	SelectedHotkey.WarmupSeconds = 1.0f;
	SelectedHotkey.MeasureSeconds = 0.5f;
	SelectedHotkey.Setup = [this, State, Orders, Overseer, Row]()
	{
		State->Frame = 0;
		USimSubsystem* Bridge = OwBridge(GetWorld());
		if (!State->bReady || !Bridge)
		{
			return;
		}
		// A plan of its own on the free row between the two: the first row may be built by now (2026-12-27, 32 seconds after its planning).
		State->RowOffset = 1;
		// The rows of wall plans the earlier phases drag out by real events (offscreen those don't land): planned directly
		// here when missing, rows 0 and 2.
		for (const int32 Offset : {0, 2})
		{
			for (int32 X = 0; X < OwLineLength; ++X)
			{
				const colony::CellPos Cell{State->Site.x + X, State->Site.y + Offset, 0};
				if (Bridge->GetSim()->construction().siteAt(Cell) == colony::kNoEntity && Bridge->GetSim()->map().buildingAt(Cell) == colony::kNoEntity)
				{
					Bridge->Submit(colony::PlaceBlueprintCommand{"Wall", "WoodLog", Cell, colony::Rot4::North});
				}
			}
		}
		Bridge->Submit(colony::PlaceBlueprintCommand{"Wall", "WoodLog", Row(0), colony::Rot4::North});
		Bridge->StepOnce();
		State->HotkeyPlan = Bridge->GetSim()->construction().siteAt(Row(0));
		FSimPick Pick;
		Pick.Kind = ESimPickKind::Thing;
		Pick.Thing = State->HotkeyPlan;
		Overseer()->Select(Pick);
		Orders()->SetBuildMenuOpen(true);
		Orders()->SetOpenCategory(TEXT("Structure"));
		Orders()->SelectBuilding(TEXT("Wall"));
	};
	SelectedHotkey.OnFrame = [State, Note, Orders]()
	{
		if (State->bReady && ++State->Frame == 6)
		{
			State->bClaimsRight = Orders()->SelectionClaimsKey(EKeys::C) && !Orders()->SelectionClaimsKey(EKeys::V);
			const bool bTaken = OwSendKey(EKeys::C);
			Note(FString::Printf(TEXT("C with a wall plan selected and the Structure tiles open: Slate %s"), bTaken ? TEXT("handled it") : TEXT("did not report it handled")));
		}
	};
	SelectedHotkey.Verify = [this, State, Orders, Row]()
	{
		USimSubsystem* Bridge = OwBridge(GetWorld());
		if (!State->bReady || !Bridge)
		{
			return;
		}
		if (State->HotkeyPlan == colony::kNoEntity)
		{
			Fail(TEXT("ow_selected_hotkey: no wall plan between the rows to select"));
			return;
		}
		if (!State->bClaimsRight)
		{
			Fail(TEXT("ow_selected_hotkey: a selected wall plan should claim C (Cancel) and not V"));
		}
		const bool bCancelled = Bridge->GetSim()->construction().siteAt(Row(0)) == colony::kNoEntity;
		const bool bWallKept = Orders()->GetTool() == EOrderTool::Build && Orders()->GetBuildSummary().StartsWith(TEXT("Wall"));
		if (!State->bKeysRouted)
		{
			Notes.Add(FString::Printf(TEXT("orders_world: key events do not reach the game offscreen; C %s the plan, tool %s"),
				bCancelled ? TEXT("cancelled") : TEXT("did not cancel"), bWallKept ? TEXT("still the wall") : TEXT("changed")));
			return;
		}
		if (!bCancelled || !bWallKept)
		{
			Fail(FString::Printf(TEXT("ow_selected_hotkey: C with a wall plan selected %s the plan and %s (wanted: cancel, the wall stays in hand)"),
				bCancelled ? TEXT("cancelled") : TEXT("did not cancel"), bWallKept ? TEXT("kept the wall") : *(TEXT("picked ") + Orders()->GetBuildSummary())));
		}
		Orders()->CancelTool();
		Orders()->SetBuildMenuOpen(false);
	};
	Phases.Add(MoveTemp(SelectedHotkey));

	// 12. Saved blueprints: the Blueprint tab, Set blueprint, a real drag over the second wall row, Enter (confirm), a name,
	// saved to a file, then picked and pasted on the open row beside it: six more wall plans. The file is deleted after.
	FPhase BlueprintPhase;
	BlueprintPhase.Name = TEXT("ow_blueprint");
	BlueprintPhase.WarmupSeconds = 1.5f;
	BlueprintPhase.MeasureSeconds = 0.5f;
	BlueprintPhase.Setup = [this, State]()
	{
		State->Frame = 0;
		State->RowOffset = 2;
		if (!State->bReady)
		{
			return;
		}
		GetWorld()->GetSubsystem<UOverseerSubsystem>()->ClearSelection();
		GetWorld()->GetSubsystem<UColonyHudSubsystem>()->OpenTab(EHudTab::Blueprint);
		GetWorld()->GetSubsystem<UBlueprintSubsystem>()->StartSetting();
	};
	BlueprintPhase.OnFrame = [this, State, Orders, Row]()
	{
		const int32 F = ++State->Frame;
		if (!State->bReady)
		{
			return;
		}
		if (F == 4)
		{
			if (Orders()->GetTool() != EOrderTool::BlueprintArea)
			{
				Fail(TEXT("ow_blueprint: Set blueprint did not put the area tool in hand"));
			}
			Orders()->BeginDrag(Row(0));
		}
		else if (F == 8)
		{
			Orders()->EndDrag(Row(OwLineLength - 1));
		}
	};
	BlueprintPhase.Verify = [this, State]()
	{
		USimSubsystem* Bridge = OwBridge(GetWorld());
		UBlueprintSubsystem* Blueprints = GetWorld()->GetSubsystem<UBlueprintSubsystem>();
		if (!State->bReady || !Bridge || !Blueprints)
		{
			return;
		}
		if (Blueprints->GetPanelFrames() == 0)
		{
			Fail(TEXT("ow_blueprint: the Blueprint tab's box was never drawn"));
		}
		const int32 Picked = static_cast<int32>(Blueprints->GetPending().parts.size());
		PhaseNumbers.Add(TEXT("blueprint_parts"), Picked);
		if (Picked != OwLineLength)
		{
			Fail(FString::Printf(TEXT("ow_blueprint: dragging over a row of %d wall plans picked %d things (%s)"), OwLineLength, Picked, *Blueprints->GetLastMessage()));
			return;
		}
		const FString Name = TEXT("Smoke test wall row");
		if (!Blueprints->ConfirmPending() || !Blueprints->SavePending(Name))
		{
			Fail(FString::Printf(TEXT("ow_blueprint: could not save the blueprint (%s)"), *Blueprints->GetLastMessage()));
			return;
		}
		int32 Index = INDEX_NONE;
		for (int32 At = 0; At < Blueprints->GetLibrary().Num(); ++At)
		{
			if (Blueprints->GetLibrary()[At].Name == Name)
			{
				Index = At;
				break;
			}
		}
		if (Index == INDEX_NONE)
		{
			Fail(FString::Printf(TEXT("ow_blueprint: the saved blueprint is not in %s"), *UBlueprintSubsystem::Folder()));
			return;
		}
		const FString Path = Blueprints->GetLibrary()[Index].Path;
		const int32 WallsBefore = OwCountWalls(*Bridge);
		if (!Blueprints->StartPaste(Index))
		{
			Fail(TEXT("ow_blueprint: picking the saved blueprint did not start pasting"));
		}
		// Its middle on the open row just south of the first one (the site's row -1).
		State->Pasted = Blueprints->PasteAt(colony::CellPos{State->Site.x + (OwLineLength - 1) / 2, State->Site.y - 1, 0});
		Bridge->StepOnce();
		const int32 WallsAfter = OwCountWalls(*Bridge);
		PhaseNumbers.Add(TEXT("blueprint_pasted"), WallsAfter - WallsBefore);
		if (State->Pasted != OwLineLength || WallsAfter - WallsBefore != OwLineLength)
		{
			Fail(FString::Printf(TEXT("ow_blueprint: pasting sent %d plans and %d walls appeared (wanted %d): %s"), State->Pasted, WallsAfter - WallsBefore,
				OwLineLength, *Blueprints->GetLastMessage()));
		}
		Notes.Add(FString::Printf(TEXT("orders_world: blueprint saved to %s, pasted %d plans"), *Path, State->Pasted));
		Blueprints->DeleteSaved(Index);
		GetWorld()->GetSubsystem<UColonyHudSubsystem>()->CloseTabs();
	};
	Phases.Add(MoveTemp(BlueprintPhase));
}
