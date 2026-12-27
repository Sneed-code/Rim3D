// Smoke test `colonyview` (sneed 2026-12-25, docs/design/frame-cost.md): what a frame of the colony view costs with a
// premade building standing, against the same place seen while controlling a pawn. The colony view once ran at 16 fps where
// the pawn's view ran at 58: its bottom bar was a Windows window of its own. Each view is measured with the frame split into
// its parts (FrameCost.h); the last phases draw the interface the old way, so one run shows before and after.
// It fails when a panel is a window of its own again, when the interface's points are copied many times over, when the ghost
// of a premade building is worked out every frame, and when three of the colony views take far longer than the pawn's view of the
// same run (so a busy PC, slow in both or for a moment, passes).
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "BlueprintSubsystem.h"
#include "ColonyHudSubsystem.h"
#include "FrameCost.h"
#include "HudOneWindow.h"
#include "OrdersSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Blueprints.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	const FVector ColonyViewSmokeOrigin(-760000.0, 420000.0, 0.0);
	constexpr int32 ColonyViewSmokeMap = 256;
	// The budget: the colony view may take twice the pawn view's frame and this much more. On 2026-12-25 it took 62 ms
	// against 17 (44 allowed).
	constexpr double ColonyViewSmokeSpareMs = 10.0;
	// So many views over it are a fault: something else on the PC can slow down one or two of them, ours slows down all.
	constexpr int32 ColonyViewSmokeSlowViews = 3;
	// The points are allowed to be copied this many times (cutting repeats the few that two commands share).
	constexpr int32 ColonyViewSmokePointCopies = 3;
	constexpr double ColonyViewSmokeGhostMove = 1.0;  // seconds the ghost stands before it moves a cell

	struct FColonyViewSmokeState
	{
		colony::CellPos Corner = colony::CellPos{150, 120, 0};
		colony::SavedBlueprint Kit;
		bool bCollecting = false;
		int32 MostWindows = 0;
		int32 MostPoints = 0;
		int32 MostHanded = 0;
		int64 MostHandedOld = 0;
		int32 MostCommands = 0;
		int32 GhostBuilds = 0;
		int32 GhostFrames = 0;
		int32 GhostMoves = 0;
		double PhaseStart = 0.0;
		double PawnFrameMs = 0.0;
		int32 SlowViews = 0;
		TMap<FString, double> FrameMs;
	};

	void ColonyViewSmokeSet(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}
}

void USmokeTestSubsystem::BuildColonyViewPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	TimeoutSeconds = FMath::Max(TimeoutSeconds, 480.0);
	const TSharedRef<FColonyViewSmokeState> State = MakeShared<FColonyViewSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto Orders = [this]() { return GetWorld()->GetSubsystem<UOrdersSubsystem>(); };
	const auto Blueprints = [this]() { return GetWorld()->GetSubsystem<UBlueprintSubsystem>(); };
	const auto Aim = [=](float Notches)
	{
		if (AOverseerPawn* Pawn = Overseer()->GetOverseerPawn())
		{
			Pawn->ResetView();
			Pawn->Zoom(Notches);
			Pawn->FocusOn(Bridge()->SimToWorld(State->Corner.x + 10.0f, State->Corner.y + 8.0f, 0));
			Pawn->SnapCamera();
		}
	};
	const auto MedianMs = [this]()
	{
		TArray<float> Frames;
		for (const FFrameSample& Sample : Samples)
		{
			Frames.Add(Sample.FrameMs);
		}
		Frames.Sort();
		return Frames.IsEmpty() ? 0.0 : static_cast<double>(Frames[Frames.Num() / 2]);
	};

	// One measured view. `bJudge`: it is drawn the way the game does it now, and must keep to the budget.
	const auto AddView = [=, this](const FString& Name, bool bJudge, float Warm, TFunction<void()> Setup, TFunction<void()> EveryFrame, TFunction<void()> Check)
	{
		FPhase View;
		View.Name = Name;
		View.WarmupSeconds = Warm;
		View.MeasureSeconds = 6.0f;
		View.bScreenshotInWarmup = true;
		View.Setup = [=]()
		{
			State->bCollecting = false;
			State->MostWindows = State->MostPoints = State->MostHanded = State->MostCommands = 0;
			State->MostHandedOld = 0;
			Setup();
		};
		View.OnFrame = [=, this]()
		{
			if (PhaseTime >= Warm)
			{
				if (!State->bCollecting)
				{
					State->bCollecting = true;
					State->PhaseStart = FPlatformTime::Seconds();
					FrameCost::StartCollecting();
				}
				const HudOneWindow::FDrawn Drawn = HudOneWindow::LastDrawn();
				State->MostWindows = FMath::Max(State->MostWindows, HudOneWindow::ExtraWindows());
				State->MostPoints = FMath::Max(State->MostPoints, Drawn.Points);
				State->MostHanded = FMath::Max(State->MostHanded, Drawn.PointsHanded);
				State->MostHandedOld = FMath::Max(State->MostHandedOld, Drawn.PointsHandedOld);
				State->MostCommands = FMath::Max(State->MostCommands, Drawn.Commands);
			}
			if (EveryFrame)
			{
				EveryFrame();
			}
		};
		View.Verify = [=, this]()
		{
			const FrameCost::FWindow Cost = FrameCost::Collected();
			const double Ms = MedianMs();
			State->FrameMs.Add(Name, Ms);
			PhaseNumbers.Add(TEXT("medianFrameMs"), Ms);
			PhaseNumbers.Add(TEXT("extraWindows"), State->MostWindows);
			PhaseNumbers.Add(TEXT("interfaceCommands"), State->MostCommands);
			PhaseNumbers.Add(TEXT("interfacePoints"), State->MostPoints);
			PhaseNumbers.Add(TEXT("interfacePointsCopied"), State->MostHanded);
			PhaseNumbers.Add(TEXT("interfaceOnScreenMs"), Cost.PartMs(TEXT("putting the interface on screen")));
			Notes.Add(FString::Printf(TEXT("%s: median %.1f ms; %d windows beside the game's own; interface of %d commands and %d points, %d copied (the old way %lld); %s"), *Name, Ms,
				State->MostWindows, State->MostCommands, State->MostPoints, State->MostHanded, State->MostHandedOld, *Cost.Describe(12)));
			if (Cost.Frames == 0 || Cost.Parts.IsEmpty())
			{
				Fail(FString::Printf(TEXT("%s: the frame's parts were not measured"), *Name));
			}
			if (bJudge)
			{
				if (State->MostPoints == 0)
				{
					Fail(FString::Printf(TEXT("%s: no interface was drawn"), *Name));
				}
				if (State->MostWindows > 0)
				{
					Fail(FString::Printf(TEXT("%s: %d panels are Windows windows of their own (HudOneWindow.h)"), *Name, State->MostWindows));
				}
				if (State->MostHanded > State->MostPoints * ColonyViewSmokePointCopies)
				{
					Fail(FString::Printf(TEXT("%s: the interface's %d points are copied as %d"), *Name, State->MostPoints, State->MostHanded));
				}
				const double Budget = State->PawnFrameMs * 2.0 + ColonyViewSmokeSpareMs;
				if (State->PawnFrameMs > 0.0 && Ms > Budget)
				{
					const FString Slow = FString::Printf(TEXT("%s: %.1f ms a frame, over the budget of %.1f (the pawn's view took %.1f in the same run)"), *Name, Ms, Budget, State->PawnFrameMs);
					Notes.Add(Slow);
					if (++State->SlowViews == ColonyViewSmokeSlowViews)
					{
						Fail(FString::Printf(TEXT("%s; %d views are"), *Slow, State->SlowViews));
					}
				}
			}
			if (Check)
			{
				Check();
			}
		};
		Phases.Add(MoveTemp(View));
	};

	// 1. A flat map with the Crashlanded start by daylight, and the vehicle workshop put up at once.
	FPhase Build;
	Build.Name = TEXT("colonyview_build");
	Build.WarmupSeconds = 14.0f;  // shaders and the building's first drawing settle
	Build.MeasureSeconds = 1.0f;
	Build.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Overseer() || !Hud() || !Orders() || !Blueprints())
		{
			Fail(TEXT("colonyview: a subsystem did not start (sim, overseer, hud, orders or blueprints)"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = ColonyViewSmokeMap;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(ColonyViewSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("colonyview: the game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		for (int32 Chunk = 0; Sim->time().hourOfDay() < 10 && Chunk < 200; ++Chunk)
		{
			Sim->stepMany(600);
		}
		FString Text;
		std::string Error;
		const FString Path = B->GetDataRoot() / TEXT("blueprints") / TEXT("VehicleWorkshop.json");
		if (!FFileHelper::LoadFileToString(Text, *Path) || !colony::blueprintFromJson(std::string(TCHAR_TO_UTF8(*Text)), State->Kit, Error))
		{
			Fail(FString::Printf(TEXT("colonyview: could not read %s (%s)"), *Path, UTF8_TO_TCHAR(Error.c_str())));
			return;
		}
		const int64 Before = static_cast<int64>(Sim->things().registry().view<const colony::Thing>().size());
		colony::GodModeCommand On;
		On.action = colony::GodModeAction::On;
		B->Submit(On);
		for (const colony::PlaceBlueprintCommand& Plan : colony::blueprintCommands(State->Kit, State->Corner))
		{
			B->Submit(Plan);
		}
		Sim->stepMany(300);
		B->StepOnce();
		const int64 Added = static_cast<int64>(Sim->things().registry().view<const colony::Thing>().size()) - Before;
		Notes.Add(FString::Printf(TEXT("colonyview: the workshop of %d parts added %lld things"), static_cast<int32>(State->Kit.parts.size()), static_cast<long long>(Added)));
		if (Added < 200)
		{
			Fail(FString::Printf(TEXT("colonyview: placing the workshop added only %lld things"), static_cast<long long>(Added)));
		}
		Hud()->SetLessonsForTest(false, true);
		if (!Overseer()->EnterOverseerMode())
		{
			Fail(TEXT("colonyview: the overseer camera did not start"));
			return;
		}
		Aim(0.0f);
		B->SetSpeed(1);
	};
	Phases.Add(MoveTemp(Build));

	// 2. The yardstick: the same place with a pawn under control.
	AddView(TEXT("colonyview_pawn"), false, 8.0f, [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		colony::Entity Pawn = colony::kNoEntity;
		for (const colony::Entity Found : Sim->things().registry().view<colony::Colonist>())
		{
			Pawn = Found;
			break;
		}
		if (Pawn == colony::kNoEntity)
		{
			Fail(TEXT("colonyview_pawn: nobody to control"));
			return;
		}
		Bridge()->Submit(colony::ControlPawnCommand{Pawn});
		Bridge()->StepOnce();
		Overseer()->LeaveOverseerMode();
	}, nullptr, [=, this]()
	{
		State->PawnFrameMs = State->FrameMs.FindRef(TEXT("colonyview_pawn"));
		if (Overseer()->IsOverseerActive())
		{
			Fail(TEXT("colonyview_pawn: still in the colony view"));
		}
	});

	// 3. The colony view from near to far, then with the Build menu open.
	const auto Colony = [=](float Notches)
	{
		if (!Overseer()->IsOverseerActive())
		{
			Bridge()->Submit(colony::ControlPawnCommand{});
			Bridge()->StepOnce();
			Overseer()->EnterOverseerMode();
		}
		Aim(Notches);
	};
	AddView(TEXT("colonyview_near"), true, 5.0f, [=]() { Colony(6.0f); }, nullptr, nullptr);
	AddView(TEXT("colonyview_mid"), true, 4.0f, [=]() { Colony(0.0f); }, nullptr, nullptr);
	AddView(TEXT("colonyview_far"), true, 5.0f, [=]() { Colony(-8.0f); }, nullptr, nullptr);
	AddView(TEXT("colonyview_build_menu"), true, 4.0f, [=]()
	{
		Colony(0.0f);
		Hud()->OpenTab(EHudTab::Build);
	}, nullptr, nullptr);

	// 4. A premade building in hand: its ghost of over a thousand parts, moved a cell now and then.
	AddView(TEXT("colonyview_ghost"), true, 4.0f, [=, this]()
	{
		Hud()->OpenTab(EHudTab::Blueprint);
		Blueprints()->ReloadLibrary();
		int32 Index = INDEX_NONE;
		for (int32 At = 0; At < Blueprints()->GetLibrary().Num() && Index == INDEX_NONE; ++At)
		{
			Index = Blueprints()->GetLibrary()[At].Blueprint.name == State->Kit.name ? At : INDEX_NONE;
		}
		Orders()->SetMouseDriven(false);
		if (!Blueprints()->StartPaste(Index))
		{
			Fail(FString::Printf(TEXT("colonyview_ghost: the workshop could not be picked (%s)"), *Blueprints()->GetLastMessage()));
		}
		State->GhostFrames = 0;
		State->GhostMoves = 0;
		State->GhostBuilds = -1;
	}, [=]()
	{
		if (State->bCollecting)
		{
			if (State->GhostBuilds < 0)
			{
				State->GhostBuilds = Blueprints()->GetGhostBuilds();
			}
			State->GhostFrames += Blueprints()->IsGhostUp() ? 1 : 0;
			State->GhostMoves = static_cast<int32>((FPlatformTime::Seconds() - State->PhaseStart) / ColonyViewSmokeGhostMove);
		}
		Orders()->SetHoverCell(colony::CellPos{State->Corner.x - 14 + State->GhostMoves % 4, State->Corner.y + 8, 0});
	}, [=, this]()
	{
		const double Seconds = FPlatformTime::Seconds() - State->PhaseStart;
		const int32 Builds = Blueprints()->GetGhostBuilds() - State->GhostBuilds;
		PhaseNumbers.Add(TEXT("ghostBuilds"), Builds);
		if (State->GhostFrames == 0)
		{
			Fail(TEXT("colonyview_ghost: no ghost was drawn"));
		}
		// Four a second and one for each move, however fast the frames come.
		if (Builds > static_cast<int32>(Seconds * 4.0) + State->GhostMoves + 4)
		{
			Fail(FString::Printf(TEXT("colonyview_ghost: worked out %d times in %.1f s"), Builds, Seconds));
		}
		Orders()->SetMouseDriven(true);
		Hud()->CloseTabs();
	});

	// 5. The interface as it was before 2026-12-25, for the numbers only (an offscreen run may not make the extra window).
	const auto OldWay = [](bool bOld)
	{
		ColonyViewSmokeSet(TEXT("UI.OneWindow"), bOld ? 0.0f : 1.0f);
		ColonyViewSmokeSet(TEXT("UI.SplitDraws"), bOld ? 0.0f : 1.0f);
	};
	AddView(TEXT("colonyview_old_mid"), false, 4.0f, [=]()
	{
		OldWay(true);
		Colony(0.0f);
	}, nullptr, nullptr);
	AddView(TEXT("colonyview_old_build_menu"), false, 4.0f, [=]() { Hud()->OpenTab(EHudTab::Build); }, nullptr, [=, this]()
	{
		OldWay(false);
		Hud()->CloseTabs();
		const auto Of = [&](const TCHAR* Name) { return State->FrameMs.FindRef(Name); };
		Notes.Add(FString::Printf(TEXT("colonyview, median frame before and after: view %.1f -> %.1f ms, with the Build menu %.1f -> %.1f ms; controlling a pawn %.1f ms"),
			Of(TEXT("colonyview_old_mid")), Of(TEXT("colonyview_mid")), Of(TEXT("colonyview_old_build_menu")), Of(TEXT("colonyview_build_menu")), State->PawnFrameMs));
	});
}
