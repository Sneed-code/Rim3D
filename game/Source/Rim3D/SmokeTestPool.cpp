// Smoke test `pool` (docs/design/pools.md): a 14 x 5 m pool under the open sky and a 10 x 5 m one in a walled room, full, with
// colonists who want a swim. Pictures: the pool from its shallow end, the edge close up, the bottom through the water, swimmers.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"

#include "PoolSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Pools.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>

namespace
{
	const FVector PoolSmokeOrigin(-1240000.0, 0.0, 0.0);

	struct FPoolSmokeState
	{
		colony::CellPos At{0, 0, 0};
		int32 MostSwimmers = 0;
		int32 MostDressed = 0;  // in swimwear
		uint32 Strokes = 0;     // a bit for each stroke seen
	};
}

void USmokeTestSubsystem::BuildPoolPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FPoolSmokeState> State = MakeShared<FPoolSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto View = [=, this](FVector From, FVector To)
	{
		const FVector Base = Bridge()->SimToWorld(static_cast<float>(State->At.x), static_cast<float>(State->At.y), 0);
		ViewFrom(Base + From * 100.0, ((To - From).Rotation()));
	};
	const auto Watch = [=, this]()
	{
		int32 Swimmers = 0;
		int32 Dressed = 0;
		for (const colony::ThingView& Thing : Bridge()->GetCurrentSnapshot().things)
		{
			Swimmers += Thing.swimming ? 1 : 0;
			Dressed += Thing.swimwear ? 1 : 0;
			State->Strokes |= Thing.swimming ? 1u << Thing.swimStroke : 0u;
		}
		State->MostSwimmers = FMath::Max(State->MostSwimmers, Swimmers);
		State->MostDressed = FMath::Max(State->MostDressed, Dressed);
	};

	FPhase Setup;
	Setup.Name = TEXT("pool_far");
	Setup.WarmupSeconds = 8.0f;
	Setup.MeasureSeconds = 2.0f;
	Setup.ScreenshotAt = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(PoolSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(11.0f, ECVF_SetByCode);
		}
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		Sim->setOutdoorOverride(26.0f);  // nobody swims in the cold
		State->At = colony::CellPos{40, 40, 0};
		const colony::CellPos At = State->At;
		for (int32 Y = At.y - 6; Y <= At.y + 24; ++Y)
		{
			for (int32 X = At.x - 6; X <= At.x + 20; ++X)
			{
				Sim->plants().remove(colony::CellPos{X, Y, 0});
			}
		}
		const auto Dig = [&](int32 X0, int32 Y0, int32 W, int32 H)
		{
			for (int32 Y = Y0; Y < Y0 + H; ++Y)
			{
				for (int32 X = X0; X < X0 + W; ++X)
				{
					Sim->things().spawn("PoolBasin", colony::CellPos{At.x + X, At.y + Y, 0});
				}
			}
		};
		Dig(0, 0, 14, 5);
		Dig(2, 12, 10, 5);
		for (int32 Y = 9; Y <= 19; ++Y)
		{
			for (int32 X = -1; X <= 14; ++X)
			{
				if (X == -1 || X == 14 || Y == 9 || Y == 19)
				{
					Sim->things().spawn(X == -1 && Y == 14 ? "Door" : "Wall", colony::CellPos{At.x + X, At.y + Y, 0});
				}
			}
		}
		Sim->pools().refresh();
		for (int32 Fill = 0; Fill < 4000; ++Fill)
		{
			bool bAll = true;
			for (const colony::Pool& Pool : Sim->pools().all())
			{
				if (!Sim->pools().isFull(Pool))
				{
					Sim->pools().pourIn(Pool);
					bAll = false;
				}
			}
			if (bAll)
			{
				break;
			}
		}
		// Six people with a free day, bored of everything but swimming.
		for (int32 I = 0; I < 6; ++I)
		{
			const colony::Entity Pawn = Sim->things().spawn("Human", colony::CellPos{At.x + 2 * I, At.y - 2, 0});
			Sim->jobs().addWorker(Pawn);
			for (int32 Hour = 0; Hour < 24; ++Hour)
			{
				Sim->submit(colony::SetScheduleCommand{Pawn, Hour, colony::ScheduleKind::Joy});
			}
		}
		B->StepOnce();
		for (const auto [Entity, Joy] : Sim->things().registry().view<colony::Joy>().each())
		{
			Joy.level = 0.1f;
			Joy.tolerance.clear();
			for (const colony::RecreationKind& Kind : Sim->recreation().rules().kinds)
			{
				if (Kind.defName != "Swimming")
				{
					Joy.tolerance.push_back(colony::JoyTolerance{Kind.defName, 0.9f});
				}
			}
			std::sort(Joy.tolerance.begin(), Joy.tolerance.end(), [](const colony::JoyTolerance& A, const colony::JoyTolerance& B) { return A.kind < B.kind; });
		}
		// To mid-morning at the pools: about the time it takes six people to change and get in.
		for (int32 I = 0; I < 900; ++I)
		{
			B->StepOnce();
		}
		B->SetSpeed(1);
		View(FVector(-6.0, -6.5, 4.2), FVector(7.0, 2.5, -0.5));
	};
	Setup.OnFrame = Watch;
	Setup.Verify = [=, this]()
	{
		const UPoolSubsystem* Pools = GetWorld()->GetSubsystem<UPoolSubsystem>();
		if (!Pools)
		{
			Fail(TEXT("pool_far: UPoolSubsystem did not start"));
			return;
		}
		const FPoolStats& Stats = Pools->GetStats();
		if (Stats.Pools != 2 || Stats.Cells != 120)
		{
			Fail(FString::Printf(TEXT("pool_far: %d pools of %d cells drawn, not 2 of 120"), Stats.Pools, Stats.Cells));
		}
		if (Stats.MissingMeshes > 0)
		{
			Fail(FString::Printf(TEXT("pool_far: %d pool pieces have no model (the codex-models and codex-art steps)"), Stats.MissingMeshes));
		}
		PhaseNumbers.Add(TEXT("pool_pieces"), Stats.Pieces);
	};
	Phases.Add(MoveTemp(Setup));

	const auto Look = [&](const TCHAR* Name, FVector From, FVector To)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.WarmupSeconds = 2.0f;
		Phase.MeasureSeconds = 2.0f;
		Phase.ScreenshotAt = 1.0f;
		Phase.Setup = [=]() { View(From, To); };
		Phase.OnFrame = Watch;
		Phases.Add(MoveTemp(Phase));
	};
	Look(TEXT("pool_edge"), FVector(-1.6, -0.9, 1.6), FVector(0.6, 1.6, -0.1));
	Look(TEXT("pool_deep"), FVector(15.3, 1.0, 1.7), FVector(12.0, 2.8, -1.6));
	// The light ripples on the floor (docs/design/water.md "Caustics"), off and on from one spot: two pictures to lay side by side. Only
	// noted, never a fail (docs/setup/record-only-checks.md).
	const auto Caustics = [&](const TCHAR* Name, int32 On)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.WarmupSeconds = 1.5f;
		Phase.MeasureSeconds = 1.5f;
		Phase.ScreenshotAt = 0.8f;
		Phase.Setup = [=]()
		{
			if (IConsoleVariable* Switch = IConsoleManager::Get().FindConsoleVariable(TEXT("Look.Caustics")))
			{
				Switch->Set(On, ECVF_SetByConsole);
			}
			View(FVector(9.5, -1.2, 2.2), FVector(10.5, 2.6, -1.0));
		};
		Phase.OnFrame = Watch;
		Phase.Verify = [=, this]()
		{
			if (On != 0 && !LoadObject<UObject>(nullptr, TEXT("/Game/Rim3D/Generated/Water/T_Caustics.T_Caustics")))
			{
				Notes.Add(TEXT("CAUSTICS CHECK (advisory): T_Caustics is missing, run the art step water-art"));
			}
		};
		Phases.Add(MoveTemp(Phase));
	};
	Caustics(TEXT("pool_caustics_off"), 0);
	Caustics(TEXT("pool_caustics_on"), 1);
	Look(TEXT("pool_swimmers"), FVector(6.0, -2.2, 1.7), FVector(7.5, 2.5, -0.2));

	FPhase Room;
	Room.Name = TEXT("pool_indoors");
	Room.WarmupSeconds = 2.0f;
	Room.MeasureSeconds = 6.0f;
	Room.ScreenshotAt = 3.0f;
	Room.Setup = [=]() { View(FVector(0.6, 10.6, 2.2), FVector(9.0, 15.0, -0.4)); };
	Room.OnFrame = Watch;
	Room.Verify = [=, this]()
	{
		if (State->MostSwimmers < 2)
		{
			Fail(FString::Printf(TEXT("pool_indoors: at most %d of 6 people swam"), State->MostSwimmers));
		}
		if (State->MostDressed < 2)
		{
			Fail(FString::Printf(TEXT("pool_indoors: at most %d of 6 people wore swimwear"), State->MostDressed));
		}
		Notes.Add(FString::Printf(TEXT("pool: up to %d swimming, %d in swimwear, strokes seen 0x%x"), State->MostSwimmers, State->MostDressed, State->Strokes));
	};
	Phases.Add(MoveTemp(Room));
}
