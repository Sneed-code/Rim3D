// Smoke test `bigbase` (sneed 2026-12-22, docs/design/big-bases.md): what a very big base costs, before and after. The sim
// puts up the same base every time (colony::setUpBigBase: 100 furnished, lit rooms, about 1,500 walls of six stuffs), and
// the same shots of it are measured twice in one run: `before` with the big-base work switched off, `after` with it on.
// Then a wall between two rooms comes out and goes back over and over, as in a fight or a rebuild, and what each change
// costs is measured, and at the end the base ages (base-wear.md). The numbers are in the result file (Saved/Smoke/bigbase.json) and a table of them in its notes. It
// fails only on what is drawn (walls missing, changes that leave something behind), never on frame rates.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"

#include "BaseWearSubsystem.h"
#include "BuildingSubsystem.h"
#include "SimSubsystem.h"
#include "WallKitSubsystem.h"

#include "ColonySim/BaseWear.h"
#include "ColonySim/BigBase.h"
#include "ColonySim/Sim.h"

namespace
{
	const FVector BigBaseSmokeOrigin(-760000.0, -680000.0, 0.0);
	constexpr int32 BigBaseSmokeMap = 160;
	// Frames between two changes: each is drawn, and seen by the numbers, before the next.
	constexpr int32 BigBaseSmokeEditFrames = 6;

	struct FBigBaseSmokeState
	{
		colony::BigBaseSpec Spec;
		int32 Edits = 0;
		int32 Frames = 0;
		FBuildingStats Buildings;  // as the phase began
		FWallKitStats Kits;
		double SlowestKitMs = 0.0;
		double KitMs = 0.0;
		int32 PiecesBefore = 0;
		int32 DrawnBefore = 0;
		int64 KitRebuildsSeen = 0;
		int32 KitChanges = 0;
		double Time = 0.0;
	};

	void BigBaseSmokeSet(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}

	/** All of the big-base work on, or drawn the way it was before. */
	void BigBaseSmokeWay(bool bAfter)
	{
		const float On = bAfter ? 1.0f : 0.0f;
		BigBaseSmokeSet(TEXT("Bases.Incremental"), On);
		BigBaseSmokeSet(TEXT("Bases.SmoothDetail"), On);
		BigBaseSmokeSet(TEXT("WallKits.LightProxies"), On);
	}
}

void USmokeTestSubsystem::BuildBigBasePhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FBigBaseSmokeState> State = MakeShared<FBigBaseSmokeState>();
	State->Spec.corner = colony::CellPos{40, 45, 0};
	TimeoutSeconds = FMath::Max(TimeoutSeconds, 540.0);
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [=, this]() { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };
	const auto Drawn = [this]() { return GetWorld()->GetSubsystem<UBuildingSubsystem>(); };
	const auto KitLayer = [this]() { return GetWorld()->GetSubsystem<UWallKitSubsystem>(); };
	// From one place to another, both in cells from the base's south-west corner and metres over the ground.
	const auto Look = [=, this](const FVector& From, const FVector& At)
	{
		if (USimSubsystem* B = Bridge())
		{
			const float X = static_cast<float>(State->Spec.corner.x);
			const float Y = static_cast<float>(State->Spec.corner.y);
			const FVector A = B->SimToWorld(X + static_cast<float>(From.X), Y + static_cast<float>(From.Y), 0) + FVector(0.0, 0.0, From.Z * 100.0);
			const FVector C = B->SimToWorld(X + static_cast<float>(At.X), Y + static_cast<float>(At.Y), 0) + FVector(0.0, 0.0, At.Z * 100.0);
			ViewFrom(A, (C - A).Rotation());
		}
	};
	const auto Remember = [=]()
	{
		State->Frames = 0;
		State->Time = 0.0;
		if (Drawn() && KitLayer())
		{
			State->Buildings = Drawn()->GetStats();
			State->Kits = KitLayer()->GetStats();
		}
	};
	// The time the sim's snapshots cost the drawing of buildings, in every phase.
	const auto PutNumbers = [=, this]()
	{
		const UBuildingSubsystem* D = Drawn();
		const UWallKitSubsystem* K = KitLayer();
		if (!D || !K)
		{
			Fail(TEXT("bigbase: no building or wall kit subsystem"));
			return;
		}
		const FBuildingStats& S = D->GetStats();
		const int64 Reads = S.Refreshes - State->Buildings.Refreshes;
		PhaseNumbers.Add(TEXT("buildingRefreshMs"), Reads > 0 ? (S.RefreshMs - State->Buildings.RefreshMs) / static_cast<double>(Reads) : 0.0);
		PhaseNumbers.Add(TEXT("buildingInstances"), static_cast<double>(S.Instances));
		PhaseNumbers.Add(TEXT("floorPieces"), S.FloorPieces);
		PhaseNumbers.Add(TEXT("wallPieces"), K->GetStats().Pieces);
		PhaseNumbers.Add(TEXT("wallLightBoxes"), K->GetStats().Proxies);
	};

	for (const bool bAfter : {false, true})
	{
		const FString Way = bAfter ? TEXT("after") : TEXT("before");

		FPhase Build;
		Build.Name = FString::Printf(TEXT("bigbase_%s_above"), *Way);
		Build.WarmupSeconds = 14.0f;  // shaders, the base's first build and its light settle
		Build.MeasureSeconds = 5.0f;
		Build.Setup = [=, this]()
		{
			USimSubsystem* B = Bridge();
			if (!B)
			{
				Fail(TEXT("USimSubsystem did not start"));
				return;
			}
			BigBaseSmokeWay(bAfter);
			FSimStartOptions Options;
			Options.Seed = 42;
			Options.MapSize = BigBaseSmokeMap;
			Options.bFlatMap = true;
			B->SetWorldOrigin(BigBaseSmokeOrigin);
			if (!B->StartSim(Options))
			{
				Fail(TEXT("The game's data did not load"));
				return;
			}
			BigBaseSmokeSet(TEXT("Sky.Hour"), 16.5f);
			BigBaseSmokeSet(TEXT("Sky.DayOfYear"), 22.5f);
			BigBaseSmokeSet(TEXT("Terrain.Roofs"), 0.0f);  // looking down into the rooms, as the overseer does
			const colony::BigBaseCounts Counts = colony::setUpBigBase(*SimOf(), State->Spec);
			if (!bAfter)
			{
				Notes.Add(FString::Printf(TEXT("bigbase: %d rooms, %d walls, %d doors, %d windows, %d floor cells, %d furniture, %d lamps, %d stacks"), Counts.rooms, Counts.walls,
					Counts.doors, Counts.windows, Counts.floors, Counts.furniture, Counts.lamps, Counts.stacks));
			}
			if (Counts.walls < 1000 || Counts.furniture < 250)
			{
				Fail(FString::Printf(TEXT("bigbase: only %d walls and %d furniture were put up"), Counts.walls, Counts.furniture));
			}
			B->SetSpeed(1);
			Remember();
			Look(FVector(40.0, -28.0, 52.0), FVector(40.0, 26.0, 0.0));
		};
		Build.Verify = [=, this]()
		{
			PutNumbers();
			if (!Drawn() || !KitLayer())
			{
				return;
			}
			const FBuildingStats& S = Drawn()->GetStats();
			const FWallKitStats& K = KitLayer()->GetStats();
			Notes.Add(FString::Printf(TEXT("bigbase %s: %lld instances in %d components, floors %d cells as %d tiles, %d kit walls of %d pieces and %d light boxes in %d components"), *Way,
				S.Instances, S.Components, S.Floors, S.FloorPieces, K.Walls, K.Pieces, K.Proxies, K.Components));
			if (S.Built < 1500 || S.Floors < 3000)
			{
				Fail(FString::Printf(TEXT("bigbase %s: only %d buildings and %d floor cells drawn"), *Way, S.Built, S.Floors));
			}
			if (bAfter && S.FloorPieces * 4 > S.Floors)
			{
				Fail(FString::Printf(TEXT("bigbase: %d floor cells still take %d tiles"), S.Floors, S.FloorPieces));
			}
			if (bAfter && K.Kits > 0 && (K.Proxies == 0 || K.Proxies > K.Walls))
			{
				Fail(FString::Printf(TEXT("bigbase: %d light boxes for %d kit walls"), K.Proxies, K.Walls));
			}
		};
		Phases.Add(MoveTemp(Build));

		struct FBigBaseShot
		{
			const TCHAR* Name;
			FVector From;
			FVector At;
			float Roofs;
			float Hour;
		};
		const FBigBaseShot Shots[] = {
			{TEXT("overseer"), FVector(28.0, 8.0, 20.0), FVector(28.0, 22.0, 0.0), 0.0f, 16.5f},
			{TEXT("outside"), FVector(-14.0, -12.0, 1.7), FVector(20.0, 10.0, 2.0), 1.0f, 16.5f},
			{TEXT("inside"), FVector(33.5, 25.5, 1.7), FVector(38.0, 28.5, 1.0), 1.0f, 16.5f},
			{TEXT("night"), FVector(28.0, 2.0, 24.0), FVector(28.0, 24.0, 0.0), 0.0f, 23.0f},
		};
		for (const FBigBaseShot& Shot : Shots)
		{
			FPhase P;
			P.Name = FString::Printf(TEXT("bigbase_%s_%s"), *Way, Shot.Name);
			P.WarmupSeconds = 5.0f;
			P.MeasureSeconds = 5.0f;
			P.Setup = [=, this]()
			{
				BigBaseSmokeSet(TEXT("Sky.Hour"), Shot.Hour);
				BigBaseSmokeSet(TEXT("Terrain.Roofs"), Shot.Roofs);
				Remember();
				Look(Shot.From, Shot.At);
			};
			P.Verify = PutNumbers;
			Phases.Add(MoveTemp(P));
		}

		// Along the base at night: lamps come into and out of the light budget all the way.
		FPhase Flight;
		Flight.Name = FString::Printf(TEXT("bigbase_%s_flight"), *Way);
		Flight.WarmupSeconds = 1.0f;
		Flight.MeasureSeconds = 9.0f;
		Flight.Setup = [=]() { Remember(); };
		Flight.OnFrame = [=, this]()
		{
			State->Time += GetWorld()->GetDeltaSeconds();
			const double X = 6.0 + FMath::Min(State->Time / 10.0, 1.0) * 66.0;
			Look(FVector(X, 4.0, 14.0), FVector(X, 20.0, 0.0));
		};
		Flight.Verify = PutNumbers;
		Phases.Add(MoveTemp(Flight));

		// A wall out, the wall back in, all over the base.
		FPhase Edits;
		Edits.Name = FString::Printf(TEXT("bigbase_%s_edits"), *Way);
		Edits.WarmupSeconds = 3.0f;
		Edits.MeasureSeconds = 10.0f;
		Edits.Setup = [=, this]()
		{
			BigBaseSmokeSet(TEXT("Sky.Hour"), 16.5f);
			Look(FVector(40.0, -10.0, 34.0), FVector(40.0, 26.0, 0.0));
			Remember();
			State->Edits = 0;
			State->SlowestKitMs = 0.0;
			State->KitMs = 0.0;
			State->KitChanges = 0;
			State->KitRebuildsSeen = KitLayer() ? KitLayer()->GetStats().Rebuilds : 0;
			State->PiecesBefore = KitLayer() ? KitLayer()->GetStats().Pieces : 0;
			State->DrawnBefore = KitLayer() ? KitLayer()->CountDrawn() : 0;
		};
		Edits.OnFrame = [=]()
		{
			colony::Sim* Sim = SimOf();
			const UWallKitSubsystem* K = KitLayer();
			if (!Sim || !K)
			{
				return;
			}
			if (K->GetStats().Rebuilds != State->KitRebuildsSeen)
			{
				State->KitRebuildsSeen = K->GetStats().Rebuilds;
				State->KitMs += K->GetStats().LastMs;
				State->SlowestKitMs = FMath::Max(State->SlowestKitMs, K->GetStats().LastMs);
				++State->KitChanges;
			}
			if (++State->Frames % BigBaseSmokeEditFrames == 0)
			{
				colony::editBigBase(*Sim, State->Spec, State->Edits++);
			}
		};
		Edits.Verify = [=, this]()
		{
			PutNumbers();
			colony::Sim* Sim = SimOf();
			USimSubsystem* B = Bridge();
			if (!Sim || !B || !Drawn() || !KitLayer())
			{
				return;
			}
			const FBuildingStats Before = State->Buildings;
			const FWallKitStats KitsBefore = State->Kits;
			const FBuildingStats& S = Drawn()->GetStats();
			const FWallKitStats& K = KitLayer()->GetStats();
			const double Edited = FMath::Max(1, State->Edits);
			const double KitEach = State->KitChanges > 0 ? State->KitMs / State->KitChanges : 0.0;
			const double Relaid = static_cast<double>(K.Relaid - KitsBefore.Relaid) / Edited;
			const double Swapped = static_cast<double>((K.PiecesAdded - KitsBefore.PiecesAdded) + (K.PiecesRemoved - KitsBefore.PiecesRemoved) +
				(S.InstancesAdded - Before.InstancesAdded) + (S.InstancesRemoved - Before.InstancesRemoved)) / Edited;
			PhaseNumbers.Add(TEXT("edits"), State->Edits);
			PhaseNumbers.Add(TEXT("wallsLaidPerEdit"), Relaid);
			PhaseNumbers.Add(TEXT("piecesSwappedPerEdit"), Swapped);
			PhaseNumbers.Add(TEXT("wallMsPerEdit"), KitEach);
			PhaseNumbers.Add(TEXT("wallMsSlowest"), State->SlowestKitMs);
			Notes.Add(FString::Printf(TEXT("bigbase %s: %d wall changes, each laid %.0f walls, swapped %.0f pieces and took the wall layer %.2f ms (slowest %.2f)"), *Way, State->Edits, Relaid,
				Swapped, KitEach, State->SlowestKitMs));
			if (State->Edits == 0)
			{
				Fail(TEXT("bigbase: no wall was changed"));
				return;
			}
			if (bAfter && K.Kits > 0 && Relaid * 4.0 > static_cast<double>(K.Walls))
			{
				Fail(FString::Printf(TEXT("bigbase: one wall change still lays %.0f of %d walls again"), Relaid, K.Walls));
			}
			// Everything back in its place: the base must be drawn exactly as it was.
			if (State->Edits % 2 == 1)
			{
				colony::editBigBase(*Sim, State->Spec, State->Edits++);
			}
			B->StepOnce();
			Drawn()->Refresh();
			KitLayer()->Tick(0.0f);
			if (KitLayer()->GetStats().Pieces != State->PiecesBefore)
			{
				Fail(FString::Printf(TEXT("bigbase %s: %d wall pieces after the changes, %d before them"), *Way, KitLayer()->GetStats().Pieces, State->PiecesBefore));
			}
			if (KitLayer()->CountDrawn() != State->DrawnBefore)
			{
				Fail(FString::Printf(TEXT("bigbase %s: %d wall pieces on screen after the changes, %d before them"), *Way, KitLayer()->CountDrawn(), State->DrawnBefore));
			}
			if (bAfter)
			{
				BigBaseSmokeSet(TEXT("Terrain.Roofs"), -1.0f);
				BigBaseSmokeWay(true);
			}
		};
		Phases.Add(MoveTemp(Edits));
	}

	// The same base ageing (docs/design/base-wear.md): without any detail or wear, as new, after a season and after a year of
	// tropical weather, aged by the sim's own rules. The pictures show it, the frame rates what it costs.
	struct FBigBaseAge
	{
		const TCHAR* Name;
		int32 Days;
		float Setting;
		float Detail;
	};
	const FBigBaseAge Ages[] = {
		{TEXT("plain"), 0, 0.0f, 0.0f}, {TEXT("new"), 0, 0.0f, 2.0f}, {TEXT("season"), 15, 2.0f, 2.0f}, {TEXT("year"), 45, 2.0f, 2.0f}};
	for (const FBigBaseAge& Age : Ages)
	{
		FPhase P;
		P.Name = FString::Printf(TEXT("bigbase_wear_%s"), Age.Name);
		P.WarmupSeconds = 6.0f;
		P.MeasureSeconds = 4.0f;
		P.Setup = [=, this]()
		{
			colony::Sim* Sim = SimOf();
			if (!Sim)
			{
				Fail(TEXT("bigbase: no sim to age the base in"));
				return;
			}
			BigBaseSmokeSet(TEXT("Gfx.BaseWear"), Age.Setting);
			BigBaseSmokeSet(TEXT("Gfx.SurfaceDetail"), Age.Detail);
			BigBaseSmokeSet(TEXT("Terrain.Roofs"), 1.0f);
			for (int32 Hour = 0; Hour < Age.Days * 24; ++Hour)
			{
				Sim->baseWear().hour(Hour % 3 == 0 ? 0.6f : 0.0f, 28.0f);
			}
			Remember();
			Look(FVector(-5.0, -4.5, 1.7), FVector(6.0, 1.5, 1.6));
		};
		P.Verify = [=, this]()
		{
			PutNumbers();
			const UBaseWearSubsystem* Wear = GetWorld()->GetSubsystem<UBaseWearSubsystem>();
			if (!Wear)
			{
				Fail(TEXT("bigbase: no wear subsystem"));
				return;
			}
			Notes.Add(FString::Printf(TEXT("bigbase wear %s: %s"), Age.Name, *Wear->Describe()));
			if (Age.Detail > 0.0f && (!Wear->IsReady() || Wear->GetUploads() == 0))
			{
				Fail(FString::Printf(TEXT("bigbase wear %s: nothing was sent to the materials (%s)"), Age.Name, *Wear->Describe()));
			}
		};
		if (Age.Detail > 0.0f)
		{
			P.Ready = [this]()
			{
				const UBaseWearSubsystem* Wear = GetWorld()->GetSubsystem<UBaseWearSubsystem>();
				return Wear && Wear->IsReady() && Wear->GetUploads() > 0;
			};
		}
		Phases.Add(MoveTemp(P));
	}
}
