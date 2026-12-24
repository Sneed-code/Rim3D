// Smoke test `gliders` (docs/design/gliders.md): the controlled colonist up in the air with each kind of glider in turn, opened
// as the player does it, hanging from it, steered and down unhurt; then paratroopers from a craft that flies over.
#include "SmokeTest.h"

#include "GliderSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "ShuttleSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"

namespace
{
	struct FGliderSmokeState
	{
		colony::Entity Pilot = colony::kNoEntity;
		bool bPulled = false;
		bool bWasOpen = false;
		int32 Hung = 0;         // frames drawn hanging from it, with its model
		int32 Live = 0;         // ...and its cloth moving
		int32 Heard = 0;
		int32 Folding = 0;      // frames drawn putting it away on the ground
		float Fastest = 0.0f;
		int32 Jumpers = 0;      // the most paratroopers in the air at once
		int32 JumpersHung = 0;
		int32 Craft = 0;
	};
}

void USmokeTestSubsystem::BuildGliderPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FGliderSmokeState> State = MakeShared<FGliderSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Gliders = [this]() { return GetWorld()->GetSubsystem<UGliderSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Beside = [=, this](const colony::ThingView& View, double Back)
	{
		FVector At;
		if (Bridge()->GetBlendedLocation(View.id, At))
		{
			const FVector Ahead(FMath::Cos(View.gliding.yaw), FMath::Sin(View.gliding.yaw), 0.0);
			const FVector Eye = At + FVector(-Ahead.Y, Ahead.X, 0.0) * Back + Ahead * (Back * 0.5) + FVector(0.0, 0.0, Back * 0.2);
			ViewFrom(Eye, (At + FVector(0.0, 0.0, 200.0) - Eye).Rotation());
		}
	};

	bool bFirst = true;
	for (const TCHAR* Kind : {TEXT("Glider_Cloth"), TEXT("Glider_Patched"), TEXT("Glider_Delta"), TEXT("Glider_Canopy"), TEXT("Parachute_Round")})
	{
		const FString Def = Kind;
		const bool bStart = bFirst;
		bFirst = false;
		FPhase Fly;
		Fly.Name = FString::Printf(TEXT("gliders_%s"), *Def.ToLower());
		Fly.WarmupSeconds = bStart ? 8.0f : 3.0f;
		Fly.MeasureSeconds = 3.0f;
		Fly.Ready = [=]() { return State->Hung > 0; };
		Fly.Setup = [=, this]()
		{
			USimSubsystem* B = Bridge();
			if (!B || !Gliders())
			{
				Fail(TEXT("USimSubsystem or UGliderSubsystem did not start"));
				return;
			}
			if (bStart)
			{
				B->SetWorldOrigin(FVector::ZeroVector);
				FSimStartOptions Options;
				Options.Seed = 11;
				Options.MapSize = 300;
				Options.bFlatMap = true;
				Options.Scenario = TEXT("Crashlanded");
				if (!B->StartSim(Options))
				{
					Fail(TEXT("The game's data did not load"));
					return;
				}
				if (USkySubsystem* Light = GetWorld()->GetSubsystem<USkySubsystem>())
				{
					Light->SetHourOverride(10.0f);
				}
			}
			B->SetSpeed(1);
			if (bStart)
			{
				State->Pilot = Prot() ? Prot()->FindProtagonist() : colony::kNoEntity;
				B->StepOnce();
				if (State->Pilot == colony::kNoEntity || !Prot()->EnterDirectMode(State->Pilot))
				{
					Fail(TEXT("could not take control of the protagonist"));
					return;
				}
				Prot()->GetBody()->SetFirstPerson(false);
			}
			// Straight on, a little to the right of where the view looks.
			Gliders()->SetScripted(FVector2D(0.2, 1.0), 0.0f);
			State->bPulled = false;
			State->bWasOpen = false;
			State->Hung = 0;
			State->Live = 0;
			State->Heard = 0;
			State->Folding = 0;
			State->Fastest = 0.0f;
			colony::GliderCommand Up;
			Up.action = colony::GliderAction::Jump;
			Up.pawn = State->Pilot;
			Up.value = 90.0f;
			Up.key = TCHAR_TO_UTF8(*Def);
			B->Submit(std::move(Up));
		};
		Fly.OnFrame = [=, this]()
		{
			const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->Pilot);
			const USimPawnSubsystem* Drawn = GetWorld()->GetSubsystem<USimPawnSubsystem>();
			const ASimPawnActor* Flier = Drawn && View ? Drawn->FindPawn(View->id) : nullptr;
			State->Folding += Flier && !View->gliding.on && Flier->GetGliderFold() >= 0.0f ? 1 : 0;
			if (!View || !View->gliding.on)
			{
				return;
			}
			if (!State->bPulled && View->gliding.step > 12)
			{
				State->bPulled = Gliders()->PullOrFold();
			}
			State->bWasOpen |= View->gliding.open > 0.9f;
			State->Fastest = FMath::Max(State->Fastest, View->gliding.air);
			State->Heard = FMath::Max(State->Heard, Gliders()->GetHeard());
			const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
			if (const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(View->id) : nullptr)
			{
				State->Hung += Actor->GetGliderWeight() > 0.9f && Actor->HasGliderModel() ? 1 : 0;
				State->Live += Actor->HasLiveSail() ? 1 : 0;
			}
		};
		Fly.Verify = [=, this]()
		{
			PhaseNumbers.Add(TEXT("hungFrames"), State->Hung);
			PhaseNumbers.Add(TEXT("clothFrames"), State->Live);
			PhaseNumbers.Add(TEXT("fastestMps"), State->Fastest);
			PhaseNumbers.Add(TEXT("heard"), State->Heard);
			if (!State->bWasOpen)
			{
				Fail(FString::Printf(TEXT("%s never opened"), *Def));
			}
			else if (State->Hung == 0)
			{
				Fail(FString::Printf(TEXT("%s: nobody was drawn hanging from it (its models come with the codex-art step)"), *Def));
			}
			else if (State->Live == 0)
			{
				Fail(FString::Printf(TEXT("%s: its cloth never moved (data/gliders/%s.json)"), *Def, *Def));
			}
		};
		Phases.Add(Fly);

		// Down: on its feet, no fall counted against it.
		FPhase Down;
		Down.Name = FString::Printf(TEXT("gliders_%s_down"), *Def.ToLower());
		Down.WarmupSeconds = 2.0f;
		Down.MeasureSeconds = 1.5f;
		Down.Setup = [=]()
		{
			Bridge()->SetSpeed(3);
			Gliders()->ClearScripted();
		};
		Down.OnFrame = Fly.OnFrame;
		Down.Ready = [=]()
		{
			const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->Pilot);
			return View && !View->gliding.on;
		};
		Down.Verify = [=, this]()
		{
			Bridge()->SetSpeed(1);
			const colony::ThingView* View = Bridge()->GetCurrentSnapshot().find(State->Pilot);
			if (!View || View->dead || View->downed)
			{
				Fail(FString::Printf(TEXT("%s: the landing hurt"), *Def));
			}
			else if (View->gliding.on)
			{
				Fail(FString::Printf(TEXT("%s: still in the air"), *Def));
			}
			else if (State->Folding == 0)
			{
				Fail(FString::Printf(TEXT("%s: it was never put away"), *Def));
			}
		};
		Phases.Add(Down);
	}

	// Paratroopers.
	FPhase Drop;
	Drop.Name = TEXT("gliders_paratroopers");
	Drop.WarmupSeconds = 8.0f;
	Drop.MeasureSeconds = 6.0f;
	Drop.Ready = [=]() { return State->JumpersHung > 0; };
	Drop.Setup = [=]()
	{
		Bridge()->SetSpeed(1);
		if (Prot() && Prot()->IsDirectMode())
		{
			Prot()->ExitDirectMode();
		}
		Bridge()->Submit(colony::StartRaidCommand{"Pirate", 900.0f, colony::kRaidByDrop});
	};
	Drop.OnFrame = [=, this]()
	{
		const colony::Snapshot& Now = Bridge()->GetCurrentSnapshot();
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		if (const UShuttleSubsystem* Shuttles = GetWorld()->GetSubsystem<UShuttleSubsystem>())
		{
			State->Craft = FMath::Max(State->Craft, Shuttles->GetAirdropsDrawn());
		}
		const colony::ThingView* First = nullptr;
		int32 Up = 0;
		for (const colony::ThingView& View : Now.things)
		{
			if (!View.gliding.on || View.id == State->Pilot)
			{
				continue;
			}
			++Up;
			const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(View.id) : nullptr;
			if (Actor && Actor->GetGliderWeight() > 0.9f && Actor->HasGliderModel())
			{
				++State->JumpersHung;
				First = First ? First : &View;
			}
			First = First ? First : &View;
		}
		State->Jumpers = FMath::Max(State->Jumpers, Up);
		if (First)
		{
			Beside(*First, 2200.0);
		}
		else if (!Now.airdrops.empty())
		{
			const colony::AirdropView& Over = Now.airdrops.front();
			const FVector At(Over.x * 100.0, Over.y * 100.0, Over.z * 100.0);
			const FVector Eye = At + FVector(-FMath::Sin(Over.yaw), FMath::Cos(Over.yaw), -0.25) * 3500.0;
			ViewFrom(Eye, (At - Eye).Rotation());
		}
	};
	Drop.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("craft"), State->Craft);
		PhaseNumbers.Add(TEXT("inTheAir"), State->Jumpers);
		if (State->Craft == 0)
		{
			Fail(TEXT("gliders_paratroopers: no craft was drawn flying over"));
		}
		if (State->JumpersHung == 0)
		{
			Fail(FString::Printf(TEXT("gliders_paratroopers: %d jumped, none drawn under a parachute"), State->Jumpers));
		}
	};
	Phases.Add(Drop);
}
