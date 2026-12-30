// Smoke test `flight` (docs/design/flight.md): a jungle colony under floating rocks; a harpies' nest on one of them, then a raid
// of theirs in the air (bodies in the flight pose, wings open), and their attack from it.
#include "SmokeTest.h"

#include "NestSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "SimSubsystem.h"
#include "SkyRocksSubsystem.h"
#include "SkySubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Map.h"
#include "ColonySim/Nests.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Snapshot.h"

namespace
{
	struct FFlightSmokeState
	{
		colony::Entity Flyer = colony::kNoEntity;
		int32 Flying = 0;       // the most in the air at once
		int32 Posed = 0;        // of the flyers drawn near, the most in the flight pose
		float Highest = 0.0f;
		int32 Blows = 0;
		int32 Held = 0;
		TSet<uint32> Winged;
		TSet<uint32> Drawn;
	};
}

void USmokeTestSubsystem::BuildFlightPhases()
{
	const TSharedRef<FFlightSmokeState> State = MakeShared<FFlightSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Nests = [this]() { return GetWorld()->GetSubsystem<UNestSubsystem>(); };
	const auto Look = [](const FVector& From, const FVector& To) { return (To - From).Rotation(); };

	// 1. The nest on a floating rock.
	FPhase Nest;
	Nest.Name = TEXT("flight_nest");
	Nest.WarmupSeconds = 6.0f;
	Nest.MeasureSeconds = 2.0f;
	Nest.Ready = [=]() { return Nests() && Nests()->GetDrawn() > 0; };
	Nest.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Nests())
		{
			Fail(TEXT("USimSubsystem or UNestSubsystem did not start"));
			return;
		}
		B->SetWorldOrigin(FVector::ZeroVector);
		for (const uint64 Seed : {5ull, 8ull, 21ull, 42ull, 7ull, 3ull})
		{
			FSimStartOptions Options;
			Options.Seed = Seed;
			Options.MapSize = 400;
			Options.Scenario = TEXT("CrashlandedRainforest");  // the rocks hang over tropical land only
			Options.bWorld = true;
			Options.WorldSeed = Seed;
			if (!B->StartSim(Options))
			{
				Fail(TEXT("The game's data did not load"));
				return;
			}
			if (!B->GetSim()->map().skyRocks().nests().empty())
			{
				break;
			}
		}
		if (B->GetSim()->map().skyRocks().nests().empty())
		{
			Fail(TEXT("flight_nest: none of the seeds tried has a place for a nest"));
			return;
		}
		B->SetSpeed(1);
		if (USkySubsystem* Light = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Light->SetHourOverride(9.0f);
		}
		const colony::SkyNest& At = B->GetSim()->map().skyRocks().nests().front();
		const FVector Middle(At.x * 100.0, At.y * 100.0, At.z * 100.0);
		const FVector Eye = Middle + FVector(620.0, -520.0, 330.0);
		ViewFrom(Eye, Look(Eye, Middle));
	};
	Nest.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("nests"), Nests()->GetDrawn());
		if (!Nests()->HasModel())
		{
			Fail(TEXT("flight_nest: the nest has no model (run the harpy-nest and harpy-nest-art steps)"));
		}
		if (Nests()->GetDrawn() != static_cast<int32>(Bridge()->GetCurrentSnapshot().nests.size()))
		{
			Fail(TEXT("flight_nest: not every nest is drawn"));
		}
	};
	Phases.Add(Nest);

	// Follows a flyer from beside and a little over it, and counts what is seen.
	const auto Follow = [=, this]()
	{
		const colony::Snapshot& Now = Bridge()->GetCurrentSnapshot();
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const colony::ThingView* Best = Now.find(State->Flyer);
		int32 Flying = 0;
		int32 Posed = 0;
		for (const colony::ThingView& View : Now.things)
		{
			State->Held += View.heldBy != colony::kNoEntity ? 1 : 0;
			if (!View.flying.on)
			{
				continue;
			}
			++Flying;
			State->Highest = FMath::Max(State->Highest, View.flying.lift);
			State->Blows += View.flying.sinceBlow >= 0 ? 1 : 0;  // frames with a blow just struck: one frame may be many steps
			if (!Best || !Best->flying.on || (View.flying.strikeIn > 0 && Best->flying.strikeIn <= 0 && Best->flying.sinceBlow < 0))
			{
				Best = &View;
			}
			if (const ASimPawnActor* Actor = Pawns ? Pawns->FindPawn(View.id) : nullptr)
			{
				State->Drawn.Add(static_cast<uint32>(entt::to_integral(View.id)));
				Posed += Actor->GetFlightWeight() > 0.9f ? 1 : 0;
				if (Actor->GetHarpyWings())
				{
					State->Winged.Add(static_cast<uint32>(entt::to_integral(View.id)));
				}
			}
		}
		State->Flying = FMath::Max(State->Flying, Flying);
		State->Posed = FMath::Max(State->Posed, Posed);
		FVector At;
		if (Best && Best->flying.on && Bridge()->GetBlendedLocation(Best->id, At))
		{
			State->Flyer = Best->id;
			const FVector Ahead(FMath::Cos(Best->flying.yaw), FMath::Sin(Best->flying.yaw), 0.0);
			const FVector Eye = At + FVector(-Ahead.Y, Ahead.X, 0.0) * 620.0 + Ahead * 260.0 + FVector(0.0, 0.0, 220.0);
			ViewFrom(Eye, Look(Eye, At + FVector(0.0, 0.0, 90.0)));
		}
	};

	// 2. A raid of theirs, on the way from the nest.
	FPhase Raid;
	Raid.Name = TEXT("flight_raid");
	Raid.WarmupSeconds = 8.0f;
	Raid.MeasureSeconds = 4.0f;
	Raid.Ready = [=]() { return State->Posed > 0; };
	Raid.OnFrame = Follow;
	Raid.Setup = [=]()
	{
		Bridge()->Submit(colony::StartStrategyRaidCommand{"HarpyFeral", 300.0f, -1, "Assault", -1.0f});
	};
	Raid.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("flying"), State->Flying);
		PhaseNumbers.Add(TEXT("posed"), State->Posed);
		PhaseNumbers.Add(TEXT("highestM"), State->Highest);
		if (State->Flying == 0 || State->Posed == 0)
		{
			Fail(FString::Printf(TEXT("flight_raid: %d harpies in the air, %d of them in the flight pose"), State->Flying, State->Posed));
		}
	};
	Phases.Add(Raid);

	// 3. Among the colonists: they come down on them, and somebody may be lifted.
	FPhase Attack;
	Attack.Name = TEXT("flight_attack");
	Attack.WarmupSeconds = 10.0f;
	Attack.MeasureSeconds = 10.0f;
	Attack.Ready = [=]() { return State->Blows > 0; };
	// The first blow lands two to three and a half minutes of the game after they set out: hurried on until then, however
	// slow the PC draws (a blow stays to be seen for 60 steps).
	Attack.OnFrame = [=]()
	{
		Follow();
		for (int32 Step = 0; Step < 10 && State->Blows == 0; ++Step)
		{
			Bridge()->StepOnce();
		}
	};
	Attack.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("blows"), State->Blows);
		PhaseNumbers.Add(TEXT("heldFrames"), State->Held);
		PhaseNumbers.Add(TEXT("winged"), State->Winged.Num());
		if (State->Blows == 0)
		{
			Fail(TEXT("flight_attack: not one blow from the air"));
		}
		if (State->Winged.Num() < State->Drawn.Num())
		{
			Fail(FString::Printf(TEXT("flight_attack: %d of %d flyers were drawn without wings"), State->Drawn.Num() - State->Winged.Num(), State->Drawn.Num()));
		}
	};
	Phases.Add(Attack);
}
