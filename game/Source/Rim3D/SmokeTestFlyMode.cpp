// Smoke test `flymode` (docs/design/fly-mode.md): from the walking view the camera flies through the ground, then 60 km out and
// back at full speed with the land made round it, while the colonist stands still; then back to the colonist, and once from the
// overseer view. Distances are asked as "at least", so a slow machine passes too.
#include "SmokeTest.h"

#include "FlyModeSubsystem.h"
#include "HorizonSubsystem.h"
#include "OverseerSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "GameFramework/PlayerController.h"

#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

namespace
{
	struct FFlySmokeState
	{
		FVector From = FVector::ZeroVector;
		FVector2D Stood = FVector2D::ZeroVector;
	};
}

void USmokeTestSubsystem::BuildFlyModePhases()
{
	MaxPhaseStep = 0.1f;
	const TSharedRef<FFlySmokeState> State = MakeShared<FFlySmokeState>();
	const auto AddPhase = [this](const TCHAR* Name, TFunction<void()> Setup, float Warm, float Measure, TFunction<void()> Check)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = Warm;
		Phase.MeasureSeconds = Measure;
		Phase.Verify = MoveTemp(Check);
		Phases.Add(MoveTemp(Phase));
	};
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Fly = [this]() { return GetWorld()->GetSubsystem<UFlyModeSubsystem>(); };
	const auto Place = [=]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		const colony::Position& At = Sim->things().registry().get<colony::Position>(Prot()->GetControlled());
		return FVector2D(At.x, At.y);
	};

	AddPhase(TEXT("flymode_down"), [=, this]()
	{
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		if (!Bridge()->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		for (int32 I = 0; I < 5; ++I)
		{
			Bridge()->StepOnce();
		}
		if (!Prot()->EnterDirectMode() || !Fly()->SetOn(true))
		{
			Fail(TEXT("flymode_down: the flight didn't start from the walking view"));
			return;
		}
		State->Stood = Place();
		State->From = Fly()->GetCameraLocation();
		Fly()->SetSpeed(20.0);
		Fly()->SetScripted(FVector(0.0, 0.0, -1.0));
	}, 3.0f, 1.0f, [=, this]()
	{
		const double Fell = (State->From.Z - Fly()->GetCameraLocation().Z) / 100.0;
		if (Fell < 10.0)
		{
			Fail(FString::Printf(TEXT("flymode_down: the camera went down %.1f m only: something stops it"), Fell));
		}
		if (Prot()->IsDirectMode() || !Prot()->HasBodyInHand())
		{
			Fail(TEXT("flymode_down: the walking keys aren't at rest, or the colonist was let go"));
		}
	});

	AddPhase(TEXT("flymode_fast"), [=]()
	{
		Fly()->SetSpeed(400.0);
		Fly()->SetScripted(FVector(1.0, 0.0, 1.0));
	}, 2.0f, 1.0f, []() {});
	AddPhase(TEXT("flymode_extreme"), [=]()
	{
		State->From = Fly()->GetCameraLocation();
		Fly()->SetSpeed(UFlyModeSubsystem::kMaxSpeed);
		Fly()->SetScripted(FVector(1.0, 0.0, 0.0));
	}, 5.0f, 2.0f, [=, this]()
	{
		const double Away = FVector::Dist(State->From, Fly()->GetCameraLocation()) / 100000.0;
		const FHorizonStats& Land = GetWorld()->GetSubsystem<UHorizonSubsystem>()->GetStats();
		Notes.Add(FString::Printf(TEXT("flymode_extreme: %.1f km out, %d land tiles, %d plant blocks"), Away, Land.Tiles, Land.PlantBlocks));
		if (Away < 10.0)
		{
			Fail(FString::Printf(TEXT("flymode_extreme: only %.1f km at 10 km a second"), Away));
		}
		if (Land.Tiles > 5000)
		{
			Fail(FString::Printf(TEXT("flymode_extreme: %d land tiles pile up behind the camera"), Land.Tiles));
		}
	});

	// Stopped far out: the land there gets as fine as anywhere.
	AddPhase(TEXT("flymode_stop"), [=]() { Fly()->SetScripted(FVector::ZeroVector); }, 8.0f, 2.0f, [=, this]()
	{
		const UHorizonSubsystem* Horizon = GetWorld()->GetSubsystem<UHorizonSubsystem>();
		double Ground = 0.0;
		if (!Horizon->IsBuilt() || !Horizon->GetDrawnHeight(Fly()->GetCameraLocation(), Ground))
		{
			Fail(TEXT("flymode_stop: no land drawn far out"));
		}
	});

	AddPhase(TEXT("flymode_back"), [=]()
	{
		Fly()->ClearScripted();
		Fly()->SetOn(false);
	}, 2.0f, 1.0f, [=, this]()
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const FVector2D Now = Place();
		if (!Prot()->IsDirectMode() || !PC || PC->GetPawn() != Prot()->GetBody())
		{
			Fail(TEXT("flymode_back: the player doesn't have the colonist back"));
		}
		if (FVector2D::Distance(Now, State->Stood) > 0.5)
		{
			Fail(FString::Printf(TEXT("flymode_back: the colonist moved %.2f m during the flight"), FVector2D::Distance(Now, State->Stood)));
		}
	});

	AddPhase(TEXT("flymode_overseer"), [=, this]()
	{
		Prot()->ExitDirectMode();
		UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		const bool bStarted = Overseer->IsOverseerCamera() && Fly()->SetOn(true);
		const bool bRested = !Overseer->IsOverseerActive();
		Fly()->SetOn(false);
		if (!bStarted || !bRested || !Overseer->IsOverseerCamera())
		{
			Fail(TEXT("flymode_overseer: the flight doesn't begin and end in the overseer view"));
		}
	}, 1.0f, 1.0f, []() {});
}
