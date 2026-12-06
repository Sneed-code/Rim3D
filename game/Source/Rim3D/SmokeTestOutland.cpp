// Smoke test `outland` (docs/design/outland.md): the player's colonist walks out past the map's edge, looks back, and a
// colonist is sent out there and called back, in the game, offscreen.
#include "SmokeTest.h"

#include "HAL/PlatformTime.h"

#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <vector>

namespace
{
	const FVector OutSmokeOrigin(-2300000.0, 600000.0, 0.0);
	/** ThingView::outing for a colonist standing where it was sent (OutingLeg::Waiting + 1). */
	constexpr uint8 OutSmokeWaiting = 3;

	struct FOutSmokeState
	{
		colony::Entity Protagonist = colony::kNoEntity;
		colony::Entity Sent = colony::kNoEntity;
		int32 Row = -1;           // a map row whose west edge is walkable with open land beyond it
		FVector2D WalkStart = FVector2D::ZeroVector;
		double MaxGroundGapCm = 0.0;  // the body's feet against the sim's ground out there
		int64 StepsRun = 0;
		bool bArrived = false;
		bool bHome = false;
	};
}

void USmokeTestSubsystem::BuildOutlandPhases()
{
	const TSharedRef<FOutSmokeState> State = MakeShared<FOutSmokeState>();
	const auto AddPhase = [this](const TCHAR* Name, TFunction<void()> Setup, float Warm, float Measure, TFunction<void()> EveryFrame,
								  TFunction<void()> Check, float ShotAt = -1.0f)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = Warm;
		Phase.MeasureSeconds = Measure;
		Phase.OnFrame = MoveTemp(EveryFrame);
		Phase.Verify = MoveTemp(Check);
		Phase.ScreenshotAt = ShotAt;
		Phases.Add(MoveTemp(Phase));
	};
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto MutableSim = [=]() -> colony::Sim* { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };
	const auto ViewOf = [=](colony::Entity E) -> const colony::ThingView* { USimSubsystem* B = Bridge(); return B ? B->GetCurrentSnapshot().find(E) : nullptr; };
	// Runs the sim ahead a little each frame (the frames stay alive) until `Done` says so.
	const auto Advance = [=](TFunction<bool()> Done)
	{
		USimSubsystem* B = Bridge();
		const double Start = FPlatformTime::Seconds();
		while (B && B->GetSim() && !Done() && FPlatformTime::Seconds() - Start < 0.03)
		{
			B->StepOnce();
			++State->StepsRun;
		}
	};

	// 1. A colony on a 256 m world map; the player's colonist stands at the west edge, on a row with open land past it.
	AddPhase(TEXT("outland_start"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Prot() || !Overseer())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		B->SetWorldOrigin(OutSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		colony::Sim* Sim = MutableSim();
		if (!Sim->outerLand())
		{
			Fail(TEXT("A 256 m map has no land past its edge (Sim::outerLand is null)"));
			return;
		}
		const colony::Map& Map = Sim->map();
		// The row whose west edge is walkable with the longest straight run of open land past it (trees stand every few
		// metres out there, so a long clear run is rare; 25 m is plenty for an 8 s sprint to pass -15).
		int32 BestRun = 0;
		for (int32 Y = 8; Y < Map.height() - 8; ++Y)
		{
			// No rock or wall beside the start either: a face next to the row turns the sprint into a climb.
			bool bOpenStart = true;
			for (int32 SY = Y - 1; SY <= Y + 1; ++SY)
			{
				for (int32 SX = 0; SX < 3; ++SX)
				{
					bOpenStart = bOpenStart && Map.walkable(colony::CellPos{SX, SY, 0});
				}
			}
			if (!bOpenStart)
			{
				continue;
			}
			int32 Run = 0;
			while (Run < 50 && Map.outsideOpen(-1 - Run, Y))
			{
				++Run;
			}
			if (Run > BestRun)
			{
				BestRun = Run;
				State->Row = Y;
			}
		}
		if (BestRun < 25)
		{
			Fail(FString::Printf(TEXT("No row on the west edge with 25 m of open land past it (best %d m)"), BestRun));
			return;
		}
		std::vector<colony::Entity> Others;
		for (const auto [E, C, Pos] : Sim->things().registry().view<const colony::Colonist, colony::Position>().each())
		{
			if (C.protagonist)
			{
				State->Protagonist = E;
				Pos.x = 2.5f;
				Pos.y = State->Row + 0.5f;
			}
			else
			{
				Others.push_back(E);
			}
		}
		std::sort(Others.begin(), Others.end());
		State->Sent = Others.empty() ? colony::kNoEntity : Others.front();
		if (State->Protagonist == colony::kNoEntity || State->Sent == colony::kNoEntity)
		{
			Fail(TEXT("Crash Landed has no protagonist or no other colonist"));
			return;
		}
		B->StepOnce();
		Overseer()->EnterOverseerMode();
		Notes.Add(FString::Printf(TEXT("outland_start: west edge row %d is open for %d m past the edge"), State->Row, BestRun));
	}, 3.0f, 1.0f, [=, this]()
	{
		// Take control once the pawn is drawn (its body needs a snapshot and a frame or two first).
		UProtagonistSubsystem* P = Prot();
		if (P && !P->IsDirectMode() && State->Protagonist != colony::kNoEntity)
		{
			P->EnterDirectMode(State->Protagonist);
		}
	}, [=, this]()
	{
		UProtagonistSubsystem* P = Prot();
		if (!P || !P->IsDirectMode() || P->GetControlled() != State->Protagonist)
		{
			Fail(TEXT("Could not take control of the protagonist"));
		}
	});

	// 2. Sprint west across the edge for 8 s: the colonist leaves the map and stands on the outer land's ground.
	AddPhase(TEXT("outland_walk_out"), [=, this]()
	{
		UProtagonistSubsystem* P = Prot();
		if (!P || !P->IsDirectMode())
		{
			Fail(TEXT("outland_walk_out: not controlling the protagonist"));
			return;
		}
		AProtagonistPawn* Body = P->GetBody();
		Body->Look(FRotator::NormalizeAxis(180.0f - Body->GetYaw()), -8.0f - Body->GetPitch());  // looking along -X, out
		State->WalkStart = Body->GetSimPosition();
		State->MaxGroundGapCm = 0.0;
	}, 0.5f, 8.0f, [=, this]()
	{
		UProtagonistSubsystem* P = Prot();
		USimSubsystem* B = Bridge();
		if (!P || !P->IsDirectMode() || !B)
		{
			return;
		}
		const colony::ThingView* View = ViewOf(State->Protagonist);
		// Keep facing straight out along the row, back towards its middle if the body drifted (a trunk next to the row
		// would stop it otherwise: the PC run of 2026-12-05 stopped at x = 0 beside one).
		if (View)
		{
			const FVector Here = B->SimToWorld(View->x, View->y, 0);
			const FVector Ahead = B->SimToWorld(View->x - 6.0f, State->Row + 0.5f, 0);
			const float Want = static_cast<float>((Ahead - Here).Rotation().Yaw);
			AProtagonistPawn* Body = P->GetBody();
			Body->Look(FRotator::NormalizeAxis(Want - Body->GetYaw()), 0.0f);
		}
		P->GetBody()->SetScriptedInput(0.0, 1.0, false, true);
		FVector At;
		if (View && View->outside && B->GetBlendedLocation(View->id, At))
		{
			const double Ground = B->SimToWorld(View->x, View->y, 0).Z;
			State->MaxGroundGapCm = FMath::Max(State->MaxGroundGapCm, FMath::Abs(At.Z - Ground));
		}
	}, [=, this]()
	{
		const colony::ThingView* View = ViewOf(State->Protagonist);
		if (UProtagonistSubsystem* P = Prot(); P && P->IsDirectMode())
		{
			P->GetBody()->ClearScriptedInput();
		}
		if (!View)
		{
			Fail(TEXT("outland_walk_out: the protagonist is gone from the snapshot"));
			return;
		}
		Notes.Add(FString::Printf(TEXT("outland_walk_out: at (%.1f, %.1f), outside %d, feet up to %.0f cm off the sim's ground"),
			View->x, View->y, View->outside ? 1 : 0, State->MaxGroundGapCm));
		if (!View->outside || View->x > -15.0f)
		{
			Fail(FString::Printf(TEXT("outland_walk_out: sprinting west for 8 s from the edge reached x = %.1f (wanted past -15, off the map)"), View->x));
		}
		if (State->MaxGroundGapCm > 60.0)
		{
			Fail(FString::Printf(TEXT("outland_walk_out: the body was %.0f cm off the ground out there"), State->MaxGroundGapCm));
		}
	}, 7.0f);

	// 3. Turn round and look back at the colony from out there.
	AddPhase(TEXT("outland_look_back"), [=, this]()
	{
		if (UProtagonistSubsystem* P = Prot(); P && P->IsDirectMode())
		{
			AProtagonistPawn* Body = P->GetBody();
			Body->Look(FRotator::NormalizeAxis(0.0f - Body->GetYaw()), -5.0f - Body->GetPitch());
		}
	}, 1.5f, 1.0f, [] {}, [] {});

	// 4. Back to the overseer; a colonist is sent 30 m out past the west edge and stands there.
	AddPhase(TEXT("outland_send"), [=, this]()
	{
		if (UProtagonistSubsystem* P = Prot(); P && P->IsDirectMode())
		{
			P->ExitDirectMode();
		}
		Bridge()->Submit(colony::OutingCommand{State->Sent, -30.0f, State->Row + 0.5f});
		State->bArrived = false;
	}, 0.5f, 6.0f, [=, this]()
	{
		if (!State->bArrived)
		{
			Advance([=]() {
				const colony::ThingView* V = ViewOf(State->Sent);
				return V && V->outside && V->outing == OutSmokeWaiting;
			});
			const colony::ThingView* V = ViewOf(State->Sent);
			State->bArrived = V && V->outside && V->outing == OutSmokeWaiting;
			if (State->bArrived)
			{
				if (AOverseerPawn* Cam = Overseer()->GetOverseerPawn())
				{
					Cam->ResetView();
					Cam->Zoom(4.0f);
					Cam->FocusOn(Bridge()->SimToWorld(V->x + 12.0f, V->y, 0));
					Cam->SnapCamera();
				}
			}
		}
	}, [=, this]()
	{
		const colony::ThingView* V = ViewOf(State->Sent);
		Notes.Add(FString::Printf(TEXT("outland_send: after %lld steps at (%.1f, %.1f), outside %d, leg %d"), State->StepsRun,
			V ? V->x : 0.0f, V ? V->y : 0.0f, V && V->outside ? 1 : 0, V ? V->outing : 0));
		if (!State->bArrived)
		{
			Fail(TEXT("outland_send: the colonist sent 30 m past the edge never got there"));
		}
	}, 5.0f);

	// 5. Called back to the middle of the map: it walks in and goes back to work.
	AddPhase(TEXT("outland_back"), [=, this]()
	{
		const colony::Map& Map = Bridge()->GetSim()->map();
		colony::CellPos Home{Map.width() / 2, Map.height() / 2, 0};
		for (int32 R = 0; R < 30 && !Map.walkable(Home); ++R)
		{
			Home.x = Map.width() / 2 + R;
		}
		Bridge()->Submit(colony::OutingCommand{State->Sent, Home.x + 0.5f, Home.y + 0.5f});
		State->bHome = false;
	}, 0.5f, 6.0f, [=, this]()
	{
		if (!State->bHome)
		{
			Advance([=]() { const colony::ThingView* V = ViewOf(State->Sent); return V && !V->outside && V->outing == 0; });
			const colony::ThingView* V = ViewOf(State->Sent);
			State->bHome = V && !V->outside && V->outing == 0;
		}
	}, [=, this]()
	{
		if (!State->bHome)
		{
			Fail(TEXT("outland_back: the colonist called back never came home"));
		}
	});
}
