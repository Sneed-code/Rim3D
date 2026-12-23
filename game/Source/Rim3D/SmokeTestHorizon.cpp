// Smoke test `horizon` (docs/design/outer-land.md): the land past the map's edge out to the horizon, round the camera,
// seen from the edge on foot, from the overseer's height, from high up and from 5 km out; and what it costs.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"

#include "HorizonSubsystem.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

#include "ColonySim/OuterLand.h"
#include "ColonySim/Sim.h"

namespace
{
	const FVector HorizonSmokeOrigin(0.0, 0.0, 0.0);

	struct FHorizonSmokeState
	{
		double GpuWith = 0.0;
		double GpuWithout = 0.0;
		int32 MapSize = 500;
	};

	void HorizonSmokeSetCVar(const TCHAR* Name, const TCHAR* Value)
	{
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			V->Set(Value, ECVF_SetByCode);
		}
	}
}

void USmokeTestSubsystem::BuildHorizonPhases()
{
	const TSharedRef<FHorizonSmokeState> State = MakeShared<FHorizonSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Horizon = [this]() { return GetWorld()->GetSubsystem<UHorizonSubsystem>(); };
	// A point in sim metres to a world point, at the outer land's drawn height plus `Up` metres.
	const auto At = [=, this](double X, double Y, double Up)
	{
		const UHorizonSubsystem* H = Horizon();
		const colony::OuterLand* Land = H ? H->GetOuterLand() : nullptr;
		const double Ground = Land ? Land->at(X, Y).ground - Land->curvatureDrop(X, Y) : 16.0;
		return HorizonSmokeOrigin + FVector(X * 100.0, Y * 100.0, (Ground + Up) * 100.0);
	};
	const auto Numbers = [=, this](const TCHAR* Phase)
	{
		const FHorizonStats& S = Horizon()->GetStats();
		PhaseNumbers.Add(TEXT("tiles"), S.Tiles);
		PhaseNumbers.Add(TEXT("vertices"), static_cast<double>(S.Vertices));
		PhaseNumbers.Add(TEXT("finestLevel"), S.FinestLevel);
		PhaseNumbers.Add(TEXT("coarsestLevel"), S.CoarsestLevel);
		PhaseNumbers.Add(TEXT("plantBlocks"), S.PlantBlocks);
		PhaseNumbers.Add(TEXT("plants"), static_cast<double>(S.PlantInstances));
		PhaseNumbers.Add(TEXT("trees"), static_cast<double>(S.TreeInstances));
		PhaseNumbers.Add(TEXT("waterTiles"), S.WaterTiles);
		PhaseNumbers.Add(TEXT("slowestTileMs"), S.SlowestTileMs);
		Notes.Add(FString::Printf(TEXT("%s: %d tiles (levels %d-%d, %lld vertices), %d plant blocks, %lld plants, %lld trees, %d water tiles"), Phase, S.Tiles,
			S.FinestLevel, S.CoarsestLevel, S.Vertices, S.PlantBlocks, S.PlantInstances, S.TreeInstances, S.WaterTiles));
	};

	// 1. A rainforest colony on world 42: the horizon is built with the terrain.
	FPhase Setup;
	Setup.Name = TEXT("horizon_setup");
	Setup.WarmupSeconds = 6.0f;
	Setup.MeasureSeconds = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Horizon())
		{
			Fail(TEXT("USimSubsystem or UHorizonSubsystem did not start"));
			return;
		}
		B->SetWorldOrigin(HorizonSmokeOrigin);
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = State->MapSize;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		Options.WorldSeed = 42;
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		if (USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Sky->SetHourOverride(10.5f);
		}
		ViewFrom(At(State->MapSize * 0.5, -60.0, 120.0), FRotator(-25.0, 90.0, 0.0));
	};
	Setup.Verify = [=, this]()
	{
		UHorizonSubsystem* H = Horizon();
		if (!H->IsBuilt() || !H->GetOuterLand())
		{
			Fail(TEXT("horizon_setup: the horizon was not built"));
			return;
		}
		const FHorizonStats& S = H->GetStats();
		Numbers(TEXT("setup"));
		PhaseNumbers.Add(TEXT("firstBuildMs"), S.FirstBuildMs);
		PhaseNumbers.Add(TEXT("busyFactor"), PhaseBusyFactor(1000.0f / 30.0f));
		PhaseNumbers.Add(TEXT("setupMs"), S.SetupMs);
		if (S.Tiles < 50 || S.FinestLevel != 0 || S.CoarsestLevel < 9)
		{
			Fail(FString::Printf(TEXT("horizon_setup: wanted 50+ tiles from 1 m to the horizon, got %d tiles, levels %d-%d"), S.Tiles, S.FinestLevel, S.CoarsestLevel));
		}
		// Switch horizonBuildTiming (12-19): the 8 s grows by how busy the PC was in this phase (its mean frame, the build's
		// own frame left out, over 33 ms); on an idle PC it stays 8 s. Off: a flat 8 s.
		const double BuildAllowed = SmokeSwitch(TEXT("horizonBuildTiming")) ? 8000.0 * PhaseBusyFactor(1000.0f / 30.0f) : 8000.0;
		if (S.FirstBuildMs > BuildAllowed)
		{
			Fail(FString::Printf(TEXT("horizon_setup: the first build took %.0f ms (wanted under %.0f)"), S.FirstBuildMs, BuildAllowed));
		}
		// The land just outside meets the map's own ground.
		const colony::Map& Map = Bridge()->GetSim()->map();
		const colony::OuterLand& Land = *H->GetOuterLand();
		for (int32 Y = 0; Y < Map.height(); Y += 50)
		{
			const float Drawn = Map.groundHeight(0, Y) + (Map.terrain(0, Y) == colony::Terrain::Rock ? Map.rockHeight(colony::CellPos{0, Y, 0}) : 0.0f);
			if (FMath::Abs(Land.at(-0.001, Y).ground - Drawn) > 0.05f)
			{
				Fail(FString::Printf(TEXT("horizon_setup: the land outside at y %d is %.2f m, the map's edge %.2f m"), Y, Land.at(-0.001, Y).ground, Drawn));
			}
		}
	};
	Phases.Add(Setup);

	// 2. On foot at the edge, looking out.
	FPhase Edge;
	Edge.Name = TEXT("horizon_edge_ground");
	Edge.WarmupSeconds = 4.0f;
	Edge.MeasureSeconds = 3.0f;
	Edge.Setup = [=, this]() { ViewFrom(At(State->MapSize - 3.0, State->MapSize * 0.5, 1.7), FRotator(-2.0, 0.0, 0.0)); };
	Edge.Verify = [=, this]() { Numbers(TEXT("edge_ground")); };
	Phases.Add(Edge);

	// 3. The overseer's view over a corner: the edge line, the map and the land beyond meeting.
	FPhase Corner;
	Corner.Name = TEXT("horizon_edge_overseer");
	Corner.WarmupSeconds = 3.0f;
	Corner.MeasureSeconds = 2.0f;
	Corner.Setup = [=, this]()
	{
		if (UOverseerSubsystem* O = GetWorld()->GetSubsystem<UOverseerSubsystem>())
		{
			O->EnterOverseerMode();
		}
		ViewFrom(At(State->MapSize - 60.0, State->MapSize - 60.0, 70.0), FRotator(-35.0, 45.0, 0.0));
	};
	Corner.Verify = [=, this]()
	{
		Numbers(TEXT("edge_overseer"));
		if (!Horizon()->IsEdgeLineShown())
		{
			Fail(TEXT("horizon_edge_overseer: the edge line is not shown in the overseer view"));
		}
	};
	Phases.Add(Corner);

	// 3b. The far edge close up, from inside the map and from outside looking back.
	FPhase EdgeIn;
	EdgeIn.Name = TEXT("horizon_edge_in");
	EdgeIn.WarmupSeconds = 3.0f;
	EdgeIn.MeasureSeconds = 1.0f;
	EdgeIn.Setup = [=, this]() { ViewFrom(At(State->MapSize * 0.5 + 60.0, State->MapSize - 80.0, 18.0), FRotator(-12.0, 90.0, 0.0)); };
	EdgeIn.Verify = [=, this]() { Numbers(TEXT("edge_in")); };
	Phases.Add(EdgeIn);
	FPhase EdgeOut;
	EdgeOut.Name = TEXT("horizon_edge_out");
	EdgeOut.WarmupSeconds = 3.0f;
	EdgeOut.MeasureSeconds = 1.0f;
	EdgeOut.Setup = [=, this]() { ViewFrom(At(State->MapSize * 0.5 + 60.0, State->MapSize + 80.0, 18.0), FRotator(-12.0, -90.0, 0.0)); };
	EdgeOut.Verify = [=, this]() { Numbers(TEXT("edge_out")); };
	Phases.Add(EdgeOut);

	// 4. High up: 1.5 km over the map, the horizon far off and curving away.
	FPhase High;
	High.Name = TEXT("horizon_high");
	High.WarmupSeconds = 6.0f;
	High.MeasureSeconds = 3.0f;
	High.Setup = [=, this]() { ViewFrom(At(State->MapSize * 0.5, State->MapSize * 0.5, 1500.0), FRotator(-12.0, 30.0, 0.0)); };
	High.Verify = [=, this]() { Numbers(TEXT("high")); };
	Phases.Add(High);

	// 5. 5 km out from the map, 12 m up (over the trees): the fine tiles and plants have followed the camera.
	FPhase Far;
	Far.Name = TEXT("horizon_far");
	Far.WarmupSeconds = 10.0f;
	Far.MeasureSeconds = 3.0f;
	Far.Setup = [=, this]() { ViewFrom(At(State->MapSize + 5000.0, State->MapSize * 0.5, 12.0), FRotator(-6.0, 180.0, 0.0)); };
	Far.Verify = [=, this]()
	{
		Numbers(TEXT("far"));
		const FHorizonStats& S = Horizon()->GetStats();
		if (Horizon()->IsBusy())
		{
			Notes.Add(TEXT("horizon_far: still making tiles after 10 s"));
		}
		if (S.FinestLevel != 0)
		{
			Fail(FString::Printf(TEXT("horizon_far: the finest tiles near the camera are level %d (wanted 0: 1 m)"), S.FinestLevel));
		}
	};
	Phases.Add(Far);

	// 6. The cost: the same overseer shot with and without the horizon.
	FPhase CostWith;
	CostWith.Name = TEXT("horizon_cost_with");
	CostWith.WarmupSeconds = 4.0f;
	CostWith.MeasureSeconds = 6.0f;
	CostWith.Setup = [=, this]() { ViewFrom(At(State->MapSize * 0.5, -40.0, 60.0), FRotator(-20.0, 90.0, 0.0)); };
	CostWith.Verify = [=, this]()
	{
		double Sum = 0.0;
		for (const FFrameSample& F : Samples)
		{
			Sum += F.GpuMs;
		}
		State->GpuWith = Samples.Num() ? Sum / Samples.Num() : 0.0;
		Numbers(TEXT("cost_with"));
	};
	Phases.Add(CostWith);

	FPhase CostWithout;
	CostWithout.Name = TEXT("horizon_cost_without");
	CostWithout.WarmupSeconds = 4.0f;
	CostWithout.MeasureSeconds = 6.0f;
	CostWithout.Setup = [=, this]() { HorizonSmokeSetCVar(TEXT("Horizon.Enable"), TEXT("0")); };
	CostWithout.Verify = [=, this]()
	{
		double Sum = 0.0;
		for (const FFrameSample& F : Samples)
		{
			Sum += F.GpuMs;
		}
		State->GpuWithout = Samples.Num() ? Sum / Samples.Num() : 0.0;
		PhaseNumbers.Add(TEXT("gpuWithMs"), State->GpuWith);
		PhaseNumbers.Add(TEXT("gpuWithoutMs"), State->GpuWithout);
		Notes.Add(FString::Printf(TEXT("horizon cost: GPU %.2f ms with, %.2f ms without (%.2f ms)"), State->GpuWith, State->GpuWithout, State->GpuWith - State->GpuWithout));
		if (Horizon()->IsBuilt())
		{
			Fail(TEXT("horizon_cost_without: Horizon.Enable 0 left the horizon up"));
		}
		HorizonSmokeSetCVar(TEXT("Horizon.Enable"), TEXT("1"));
	};
	Phases.Add(CostWithout);
}
