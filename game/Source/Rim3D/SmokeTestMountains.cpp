// Smoke test `mountains` (docs/design/mountains.md): a world map's mountain ranges, a sheer cliff, a waterfall into its
// pool and the distant ranges on the horizon, each seen where a player would see it; and that the waterfalls are drawn
// and heard.
#include "SmokeTest.h"

#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "WaterfallSubsystem.h"

#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"

namespace
{
	const FVector MountainSmokeOrigin(0.0, 0.0, 0.0);

	struct FMountainSmokeState
	{
		int32 MapSize = 500;
		uint64 Seed = 0;
		FIntPoint Tallest = FIntPoint(-1, -1);
		FIntPoint Cliff = FIntPoint(-1, -1);
		FIntPoint CliffOut = FIntPoint(0, 0);
		float CliffHeight = 0.0f;
	};
}

void USmokeTestSubsystem::BuildMountainPhases()
{
	const TSharedRef<FMountainSmokeState> State = MakeShared<FMountainSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Falls = [this]() { return GetWorld()->GetSubsystem<UWaterfallSubsystem>(); };
	const auto Map = [=]() -> const colony::Map& { return Bridge()->GetSim()->map(); };
	// A point in sim metres, `Up` metres over the ground there.
	const auto At = [=](double X, double Y, double Up)
	{
		const colony::Map& M = Map();
		const int32 CX = FMath::Clamp(FMath::FloorToInt32(X), 0, M.width() - 1);
		const int32 CY = FMath::Clamp(FMath::FloorToInt32(Y), 0, M.height() - 1);
		return MountainSmokeOrigin + FVector(X * 100.0, Y * 100.0, (M.groundHeight(CX, CY) + Up) * 100.0);
	};
	const auto Look = [](const FVector& From, const FVector& To) { return (To - From).Rotation(); };

	// 1. A rainforest colony on a world map with mountains and a waterfall (the first of a few seeds that has one).
	FPhase Setup;
	Setup.Name = TEXT("mountains_setup");
	Setup.WarmupSeconds = 6.0f;
	Setup.MeasureSeconds = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Falls())
		{
			Fail(TEXT("USimSubsystem or UWaterfallSubsystem did not start"));
			return;
		}
		B->SetWorldOrigin(MountainSmokeOrigin);
		for (const uint64 Seed : {42ull, 7ull, 1ull, 3ull, 11ull})
		{
			FSimStartOptions Options;
			Options.Seed = Seed;
			Options.MapSize = State->MapSize;
			Options.Scenario = TEXT("Crashlanded");
			Options.bWorld = true;
			Options.WorldSeed = Seed;
			if (!B->StartSim(Options))
			{
				Fail(TEXT("The game's data did not load"));
				return;
			}
			State->Seed = Seed;
			if (!B->GetSim()->map().waterfalls().empty())
			{
				break;
			}
		}
		B->SetSpeed(0);
		if (USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Sky->SetHourOverride(10.0f);
		}
		// The tallest rock, and the tallest stretch of a range's foot (a cliff).
		const colony::Map& M = Map();
		float Tallest = 0.0f;
		for (int32 Y = 1; Y < M.height() - 1; ++Y)
		{
			for (int32 X = 1; X < M.width() - 1; ++X)
			{
				const colony::CellPos C{X, Y, 0};
				if (M.terrain(C) != colony::Terrain::Rock)
				{
					continue;
				}
				const float H = M.rockHeight(C);
				if (H > Tallest)
				{
					Tallest = H;
					State->Tallest = FIntPoint(X, Y);
				}
				static const FIntPoint Dirs[4] = {FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1)};
				for (const FIntPoint& D : Dirs)
				{
					const colony::CellPos N{X + D.X, Y + D.Y, 0};
					if (M.groundWalkable(N) && H > State->CliffHeight && X > 40 && Y > 40 && X < M.width() - 40 && Y < M.height() - 40)
					{
						State->CliffHeight = H;
						State->Cliff = FIntPoint(X, Y);
						State->CliffOut = D;
					}
				}
			}
		}
		ViewFrom(At(State->MapSize * 0.5, State->MapSize * 0.5, 160.0), FRotator(-35.0, 45.0, 0.0));
	};
	Setup.Verify = [=, this]()
	{
		const colony::Map& M = Map();
		const UWaterfallSubsystem* W = Falls();
		const FWaterfallStats& S = W->GetStats();
		PhaseNumbers.Add(TEXT("seed"), static_cast<double>(State->Seed));
		PhaseNumbers.Add(TEXT("mountainShare"), M.mountainShare());
		PhaseNumbers.Add(TEXT("waterfalls"), static_cast<double>(M.waterfalls().size()));
		PhaseNumbers.Add(TEXT("cliffM"), State->CliffHeight);
		PhaseNumbers.Add(TEXT("sheets"), S.Sheets);
		PhaseNumbers.Add(TEXT("mists"), S.Mists);
		PhaseNumbers.Add(TEXT("streams"), S.Streams);
		Notes.Add(FString::Printf(TEXT("seed %llu: mountains %.0f%%, %d waterfalls, tallest cliff foot %.0f m, %lld waterfall triangles"), State->Seed,
			M.mountainShare() * 100.0f, static_cast<int32>(M.waterfalls().size()), State->CliffHeight, S.Triangles));
		if (M.mountainShare() <= 0.0f || State->Tallest.X < 0)
		{
			Fail(TEXT("mountains_setup: the world map has no mountain range"));
		}
		if (M.waterfalls().empty())
		{
			Fail(TEXT("mountains_setup: none of the seeds tried has a waterfall"));
		}
		if (!W->IsBuilt() || S.Falls != static_cast<int32>(M.waterfalls().size()) || S.Sheets != S.Falls || S.Mists != S.Falls)
		{
			Fail(FString::Printf(TEXT("mountains_setup: %d waterfalls in the sim, %d sheets and %d mists drawn (M_Waterfall missing? run the WaterArt commandlet)"),
				static_cast<int32>(M.waterfalls().size()), S.Sheets, S.Mists));
		}
	};
	Phases.Add(Setup);

	// 2. The overseer's view of a range.
	FPhase Range;
	Range.Name = TEXT("mountains_range");
	Range.WarmupSeconds = 4.0f;
	Range.MeasureSeconds = 2.0f;
	Range.Setup = [=, this]()
	{
		if (UOverseerSubsystem* O = GetWorld()->GetSubsystem<UOverseerSubsystem>())
		{
			O->EnterOverseerMode();
		}
		const FVector2D Peak(State->Tallest.X + 0.5, State->Tallest.Y + 0.5);
		const FVector2D Middle(State->MapSize * 0.5, State->MapSize * 0.5);
		const FVector2D From = Peak + (Middle - Peak).GetSafeNormal() * 220.0;
		const FVector Eye = At(From.X, From.Y, 90.0);
		ViewFrom(Eye, Look(Eye, At(Peak.X, Peak.Y, 20.0)));
	};
	Phases.Add(Range);

	// 3. On foot before the tallest cliff, looking up at it.
	FPhase Cliff;
	Cliff.Name = TEXT("mountains_cliff");
	Cliff.WarmupSeconds = 4.0f;
	Cliff.MeasureSeconds = 2.0f;
	Cliff.Setup = [=, this]()
	{
		const FVector2D Foot(State->Cliff.X + 0.5, State->Cliff.Y + 0.5);
		const FVector2D From = Foot + FVector2D(State->CliffOut.X, State->CliffOut.Y) * 35.0;
		const FVector Eye = At(From.X, From.Y, 1.7);
		ViewFrom(Eye, Look(Eye, At(Foot.X, Foot.Y, State->CliffHeight * 0.5)));
	};
	Cliff.Verify = [=, this]()
	{
		if (State->CliffHeight < 15.0f)
		{
			Fail(FString::Printf(TEXT("mountains_cliff: the tallest stretch of a range's foot is only %.1f m"), State->CliffHeight));
		}
	};
	Phases.Add(Cliff);

	// 4. Before the waterfall: the stream, the sheet, the spray and the foaming pool, and its sound.
	FPhase Fall;
	Fall.Name = TEXT("mountains_waterfall");
	Fall.WarmupSeconds = 4.0f;
	Fall.MeasureSeconds = 3.0f;
	Fall.Setup = [=, this]()
	{
		const colony::Map& M = Map();
		if (M.waterfalls().empty())
		{
			return;
		}
		const colony::Waterfall& W = M.waterfalls().front();
		const FVector2D Lip(W.x, W.y);
		const FVector2D Out(W.nx, W.ny);
		const FVector2D From = Lip + Out * 28.0 + FVector2D(-Out.Y, Out.X) * 8.0;
		const int32 EX = FMath::Clamp(FMath::FloorToInt32(From.X), 0, M.width() - 1);
		const int32 EY = FMath::Clamp(FMath::FloorToInt32(From.Y), 0, M.height() - 1);
		const FVector Eye = MountainSmokeOrigin + FVector(From.X * 100.0, From.Y * 100.0, (FMath::Max(M.groundHeight(EX, EY), W.bottomM) + 2.5) * 100.0);
		const FVector Mid = MountainSmokeOrigin + FVector(Lip.X * 100.0, Lip.Y * 100.0, (W.bottomM + (W.topM - W.bottomM) * 0.45) * 100.0);
		ViewFrom(Eye, Look(Eye, Mid));
	};
	Fall.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("heardFalls"), Falls()->GetStats().HeldSounds);
		if (!Map().waterfalls().empty() && Falls()->GetStats().HeldSounds < 1)
		{
			Fail(TEXT("mountains_waterfall: the waterfall is not heard from 30 m"));
		}
	};
	Phases.Add(Fall);

	// 5. High over the middle, looking out past the map at the distant ranges.
	FPhase Far;
	Far.Name = TEXT("mountains_horizon");
	Far.WarmupSeconds = 6.0f;
	Far.MeasureSeconds = 2.0f;
	Far.Setup = [=, this]()
	{
		ViewFrom(At(State->MapSize * 0.5, State->MapSize * 0.5, 350.0), FRotator(-4.0, 30.0, 0.0));
	};
	Phases.Add(Far);
	FPhase Far2 = Far;
	Far2.Name = TEXT("mountains_horizon_back");
	Far2.Setup = [=, this]()
	{
		ViewFrom(At(State->MapSize * 0.5, State->MapSize * 0.5, 350.0), FRotator(-4.0, 210.0, 0.0));
	};
	Phases.Add(Far2);
}
