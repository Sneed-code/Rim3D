// Smoke test `skyrocks` (docs/design/sky-rocks.md): a jungle colony under floating rocks, seen from the ground, close by
// its waterfall, on the biggest top beside a tree, from under it, and from the overseer's camera, where the rocks in the
// way are hidden; that everything of them is drawn, and that a point on a top is where the sim has it.
#include "SmokeTest.h"

#include "LevelsSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "SkyRocksSubsystem.h"
#include "SkySubsystem.h"
#include "WaterfallSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Falls.h"
#include "ColonySim/Map.h"
#include "ColonySim/Nests.h"
#include "ColonySim/Sim.h"
#include "ColonySim/SkyRocks.h"

namespace
{
	const FVector SkyRocksSmokeOrigin(0.0, 0.0, 0.0);

	struct FSkyRocksSmokeState
	{
		int32 MapSize = 400;
		FVector Main = FVector::ZeroVector;  // the biggest rock's middle, cm
		double RadiusCm = 0.0;
		double TopCm = 0.0;
		double BottomCm = 0.0;
		colony::CellPos Hut{-1, -1, 0};
	};
}

void USmokeTestSubsystem::BuildSkyRocksPhases()
{
	const TSharedRef<FSkyRocksSmokeState> State = MakeShared<FSkyRocksSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Sky = [this]() { return GetWorld()->GetSubsystem<USkyRocksSubsystem>(); };
	const auto Map = [=]() -> const colony::Map& { return Bridge()->GetSim()->map(); };
	const auto Ground = [=](double X, double Y, double Up)
	{
		const colony::Map& M = Map();
		const int32 CX = FMath::Clamp(FMath::FloorToInt32(X), 0, M.width() - 1);
		const int32 CY = FMath::Clamp(FMath::FloorToInt32(Y), 0, M.height() - 1);
		return SkyRocksSmokeOrigin + FVector(X * 100.0, Y * 100.0, (M.groundHeight(CX, CY) + Up) * 100.0);
	};
	const auto Look = [](const FVector& From, const FVector& To) { return (To - From).Rotation(); };

	// 1. A rainforest colony, the first of a few seeds whose biggest rock has a waterfall.
	FPhase Setup;
	Setup.Name = TEXT("skyrocks_ground");
	Setup.WarmupSeconds = 6.0f;
	Setup.MeasureSeconds = 2.0f;
	Setup.Ready = [=]() { return Sky() && Sky()->IsBuilt(); };
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Sky())
		{
			Fail(TEXT("USimSubsystem or USkyRocksSubsystem did not start"));
			return;
		}
		B->SetWorldOrigin(SkyRocksSmokeOrigin);
		bool bFound = false;
		for (const uint64 Seed : {5ull, 8ull, 21ull, 42ull, 7ull, 3ull})
		{
			FSimStartOptions Options;
			Options.Seed = Seed;
			Options.MapSize = State->MapSize;
			Options.Scenario = TEXT("CrashlandedRainforest");  // the rocks hang over tropical land only
			Options.bWorld = true;
			Options.WorldSeed = Seed;
			if (!B->StartSim(Options))
			{
				Fail(TEXT("The game's data did not load"));
				return;
			}
			if (!B->GetSim()->map().skyRocks().falls().empty())
			{
				bFound = true;
				break;
			}
		}
		if (!bFound)
		{
			Fail(TEXT("skyrocks_ground: none of the seeds tried has a floating rock with a waterfall"));
			return;
		}
		B->SetSpeed(0);
		if (USkySubsystem* Light = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Light->SetHourOverride(9.0f);
		}
		const colony::SkyRock& Main = Map().skyRocks().rocks().front();
		State->Main = SkyRocksSmokeOrigin + FVector(Main.x * 100.0, Main.y * 100.0, (Main.topM + Main.bottomM) * 50.0);
		State->RadiusCm = Main.radiusM * 100.0;
		State->TopCm = Main.topM * 100.0;
		State->BottomCm = Main.bottomM * 100.0;
		const FVector2D Middle(State->MapSize * 0.5, State->MapSize * 0.5);
		const FVector2D At(Main.x, Main.y);
		FVector2D Way = (Middle - At).GetSafeNormal();
		if (Way.IsNearlyZero())
		{
			Way = FVector2D(1.0, 0.0);
		}
		const FVector2D From = At + Way * (Main.radiusM + 160.0);
		const FVector Eye = Ground(From.X, From.Y, 20.0);
		ViewFrom(Eye, Look(Eye, State->Main));
	};
	Setup.Verify = [=, this]()
	{
		const FSkyRocksStats& S = Sky()->GetStats();
		const colony::SkyRocks& Rocks = Map().skyRocks();
		PhaseNumbers.Add(TEXT("rocks"), S.Rocks);
		PhaseNumbers.Add(TEXT("distant"), S.Distant);
		PhaseNumbers.Add(TEXT("scans"), static_cast<double>(S.Scans));
		PhaseNumbers.Add(TEXT("plants"), static_cast<double>(S.Plants));
		PhaseNumbers.Add(TEXT("roots"), static_cast<double>(S.Strands));
		PhaseNumbers.Add(TEXT("oreCells"), S.OreCells);
		PhaseNumbers.Add(TEXT("mist"), S.MistBanks);
		PhaseNumbers.Add(TEXT("skinTriangles"), static_cast<double>(S.Triangles));
		PhaseNumbers.Add(TEXT("slowestUploadMs"), S.SlowestUploadMs);
		if (!Sky()->IsBuilt())
		{
			Fail(TEXT("skyrocks_ground: the rocks are not all up yet"));
		}
		if (S.KindsMissing > 0)
		{
			Fail(FString::Printf(TEXT("skyrocks_ground: %d scans or plants have no mesh (run the cliff-scans and plant art steps)"), S.KindsMissing));
		}
		if (S.Scans == 0 || S.Plants == 0 || S.Strands == 0 || S.MistBanks == 0 || S.OreCells != static_cast<int32>(Rocks.ores().size()))
		{
			Fail(FString::Printf(TEXT("skyrocks_ground: drawn %lld scans, %lld plants, %lld roots, %d banks of mist, %d of %d ore cells"), S.Scans, S.Plants, S.Strands,
				S.MistBanks, S.OreCells, static_cast<int32>(Rocks.ores().size())));
		}
		const UWaterfallSubsystem* Falls = GetWorld()->GetSubsystem<UWaterfallSubsystem>();
		if (!Falls || Falls->GetStats().SkyFalls != static_cast<int32>(Rocks.falls().size()))
		{
			Fail(TEXT("skyrocks_ground: not every waterfall off the rocks is drawn"));
		}
		for (const colony::SkyRock& Rock : Rocks.rocks())
		{
			if (Rock.bottomM < Map().heightAt(Rock.x, Rock.y, 0) + 49.0f)
			{
				Fail(FString::Printf(TEXT("skyrocks_ground: rock %d hangs lower than 50 m over the ground"), Rock.id));
			}
		}
	};
	Phases.Add(Setup);

	// 2. In the air before a waterfall.
	FPhase Fall;
	Fall.Name = TEXT("skyrocks_waterfall");
	Fall.WarmupSeconds = 4.0f;
	Fall.MeasureSeconds = 2.0f;
	Fall.Setup = [=, this]()
	{
		const colony::SkyWater& W = Map().skyRocks().falls().front();
		const FVector Lip = SkyRocksSmokeOrigin + FVector(W.x * 100.0, W.y * 100.0, W.z * 100.0);
		const FVector Out(W.nx, W.ny, 0.0);
		const FVector Eye = Lip + Out * 6500.0 + FVector(-W.ny, W.nx, 0.0) * 2500.0 + FVector(0.0, 0.0, 600.0);
		ViewFrom(Eye, Look(Eye, Lip - FVector(0.0, 0.0, 2000.0)));
	};
	Phases.Add(Fall);

	// 3. Standing at the best nest place of the biggest top, and that the game puts things where the top is.
	FPhase Top;
	Top.Name = TEXT("skyrocks_top");
	Top.WarmupSeconds = 4.0f;
	Top.MeasureSeconds = 2.0f;
	Top.Setup = [=, this]()
	{
		const colony::SkyRocks& Rocks = Map().skyRocks();
		if (Rocks.nests().empty())
		{
			Fail(TEXT("skyrocks_top: no nest place"));
			return;
		}
		const colony::SkyNest& Nest = Rocks.nests().front();
		const float H = Map().heightAt(Nest.x, Nest.y, colony::Map::kSkyLevel);
		const FVector Eye = SkyRocksSmokeOrigin + FVector(Nest.x * 100.0, Nest.y * 100.0, H * 100.0 + 170.0);
		const float Best = Rocks.topAt(Nest.x, Nest.y, H + 5.0f);
		if (!FMath::IsFinite(H) || FMath::Abs(Best - H) > 1.5f)
		{
			Fail(FString::Printf(TEXT("skyrocks_top: the walking surface is at %.1f m, the rock at %.1f m"), H, Best));
			return;
		}
		ViewFrom(Eye, FRotator(-6.0, (State->Main - Eye).Rotation().Yaw, 0.0));
	};
	Phases.Add(Top);

	// 4. From the ground right under it, looking up at the roots.
	FPhase Under;
	Under.Name = TEXT("skyrocks_under");
	Under.WarmupSeconds = 4.0f;
	Under.MeasureSeconds = 2.0f;
	Under.Setup = [=, this]()
	{
		const FVector Eye = Ground(State->Main.X * 0.01 + State->RadiusCm * 0.007, State->Main.Y * 0.01, 8.0);
		ViewFrom(Eye, Look(Eye, FVector(State->Main.X, State->Main.Y, State->BottomCm)));
	};
	Phases.Add(Under);

	// 5. Out at the horizon, where the giants hang in the haze.
	FPhase Far;
	Far.Name = TEXT("skyrocks_giants");
	Far.WarmupSeconds = 5.0f;
	Far.MeasureSeconds = 2.0f;
	Far.Setup = [=, this]()
	{
		const colony::SkyRock* Best = nullptr;
		for (const colony::SkyRock& Rock : Map().skyRocks().distant())
		{
			Best = !Best || Rock.radiusM > Best->radiusM ? &Rock : Best;
		}
		const FVector Eye = Ground(State->MapSize * 0.5, State->MapSize * 0.5, 60.0);
		ViewFrom(Eye, Best ? Look(Eye, SkyRocksSmokeOrigin + FVector(Best->x * 100.0, Best->y * 100.0, Best->bottomM * 100.0)) : FRotator::ZeroRotator);
	};
	Phases.Add(Far);

	// 6. The overseer over the biggest rock, looking down: it is out of the way.
	FPhase Above;
	Above.Name = TEXT("skyrocks_overseer");
	Above.WarmupSeconds = 4.0f;
	Above.MeasureSeconds = 2.0f;
	Above.Setup = [=, this]()
	{
		if (UOverseerSubsystem* O = GetWorld()->GetSubsystem<UOverseerSubsystem>())
		{
			O->EnterOverseerMode();
		}
		const FVector Eye(State->Main.X - 6000.0, State->Main.Y, State->TopCm + 5000.0);
		ViewFrom(Eye, Look(Eye, FVector(State->Main.X, State->Main.Y, State->BottomCm)));
	};
	Above.Verify = [=, this]()
	{
		PhaseNumbers.Add(TEXT("hiddenRocks"), Sky()->GetStats().Hidden);
		if (Sky()->GetStats().Hidden < 1 || USkyRocksSubsystem::AreShown(GetWorld()))
		{
			Fail(TEXT("skyrocks_overseer: the biggest rock is still in the overseer's way"));
		}
		if (UOverseerSubsystem* O = GetWorld()->GetSubsystem<UOverseerSubsystem>())
		{
			O->LeaveOverseerMode();
		}
	};
	Phases.Add(Above);

	// 7. The overseer gone up to the tops (Page Up), a hut stood on the rock: it is seen, on ground made level, and nothing hides it.
	FPhase Tops;
	Tops.Name = TEXT("skyrocks_tops");
	Tops.WarmupSeconds = 5.0f;
	Tops.MeasureSeconds = 2.0f;
	Tops.Setup = [=, this]()
	{
		UOverseerSubsystem* O = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		if (!O)
		{
			return;
		}
		O->EnterOverseerMode();
		const colony::Map& M = Map();
		// Somewhere with room for it.
		for (int32 Y = 6; Y < M.height() - 6 && State->Hut.x < 0; ++Y)
		{
			for (int32 X = 6; X < M.width() - 6 && State->Hut.x < 0; ++X)
			{
				bool bRoom = true;
				for (int32 K = 0; K < 49 && bRoom; ++K)
				{
					bRoom = M.walkable(colony::CellPos{X + K % 7, Y + K / 7, colony::Map::kSkyLevel});
				}
				if (bRoom)
				{
					State->Hut = colony::CellPos{X + 1, Y + 1, colony::Map::kSkyLevel};
				}
			}
		}
		if (State->Hut.x < 0)
		{
			Fail(TEXT("skyrocks_tops: no room for a hut on any top"));
			return;
		}
		for (int32 K = 0; K < 25; ++K)
		{
			if (K % 5 == 0 || K % 5 == 4 || K / 5 == 0 || K / 5 == 4)
			{
				Bridge()->Submit(colony::SpawnThingCommand{K == 2 ? "Door" : "Wall", colony::CellPos{State->Hut.x + K % 5, State->Hut.y + K / 5, State->Hut.level}, 1});
			}
		}
		Bridge()->StepOnce();  // the sim is paused for this whole test: without a step nothing is put up. Before the view is set: the ground rises
		if (AOverseerPawn* Body = O->GetOverseerPawn())
		{
			if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
			{
				PC->SetViewTarget(Body);
			}
			Body->ResetView();
			Body->FocusOn(Bridge()->SimToWorld(State->Hut.x + 2.5f, State->Hut.y + 2.5f, State->Hut.level));
			Body->SnapCamera();
		}
	};
	Tops.Verify = [=, this]()
	{
		UOverseerSubsystem* O = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		AOverseerPawn* Body = O ? O->GetOverseerPawn() : nullptr;
		const ULevelsSubsystem* Levels = GetWorld()->GetSubsystem<ULevelsSubsystem>();
		if (!Body || !Levels || !Body->IsRaised() || Levels->GetViewLevel() != colony::Map::kSkyLevel)
		{
			Fail(TEXT("skyrocks_tops: the overseer is not up on the rock"));
			return;
		}
		const FVector Middle = Bridge()->SimToWorld(State->Hut.x + 2.5f, State->Hut.y + 2.5f, State->Hut.level);
		if (FMath::Abs(Body->GetFocus().Z - Middle.Z) > 50.0 || !USkyRocksSubsystem::IsShownAt(GetWorld(), (Middle - SkyRocksSmokeOrigin) / 100.0))
		{
			Fail(TEXT("skyrocks_tops: the rock looked at is hidden, or the view is not at its height"));
		}
		PhaseNumbers.Add(TEXT("madeCells"), Sky()->GetStats().MadeCells);
		PhaseNumbers.Add(TEXT("topTrees"), Sky()->GetStats().Trees);
		if (Map().skyFill().cells.empty() || Sky()->GetStats().MadeCells < 16 || Sky()->GetStats().Trees < 1)
		{
			Fail(FString::Printf(TEXT("skyrocks_tops: %d cells of made ground and %d trees drawn"), Sky()->GetStats().MadeCells, Sky()->GetStats().Trees));
		}
		// Sunk with X it comes back down to the ground.
		Body->Raise(-1000.0);
		if (Body->IsRaised() || Levels->GetViewLevel() != 0)
		{
			Fail(TEXT("skyrocks_tops: the view did not come down to the ground again"));
		}
		O->LeaveOverseerMode();
	};
	Phases.Add(Tops);
}
