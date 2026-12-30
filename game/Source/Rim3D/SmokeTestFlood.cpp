// Smoke test `flood` (docs/design/flood.md): moving water drawn in the game. On the seed-42 512 m rainforest map, beside
// a river: a pool and a water tank are built (the pool's water drawn, the tank's hidden), the tank bursts and floods the
// ground round it, then a trench is dug from the river and the river runs into it. Each step is pictured and checked
// against the sim (flood chunks drawn, triangles), with the frame cost.
#include "SmokeTest.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "SimWaterSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <cmath>

namespace
{
	const FVector FloodSmokeOrigin(-1400000.0, 0.0, 0.0);

	void FloodSmokeSet(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}

	/** The place: a river cell (Water, on the table) with 20 m of dry, level soil running away from it along +x or -x. */
	struct FFloodSmokePlace
	{
		bool bFound = false;
		FIntPoint River = FIntPoint::ZeroValue;
		float Rise = 0.0f;  // between that land's lowest and highest spot, metres
		int32 Dir = 1;  // +1: the land is east of the river, -1 west
	};

	FFloodSmokePlace FloodSmokeFind(const colony::Map& Map)
	{
		FFloodSmokePlace Best;
		float BestRise = 1.0e9f;
		for (int32 Y = 20; Y < Map.height() - 20; Y += 2)
		{
			for (int32 X = 30; X < Map.width() - 30; ++X)
			{
				const colony::CellPos C{X, Y, 0};
				if (Map.terrain(C) != colony::Terrain::Water || std::isnan(Map.waterSurface(C)))
				{
					continue;
				}
				for (int32 Dir = -1; Dir <= 1; Dir += 2)
				{
					// The bank: the first dry cell along Dir within 4 m.
					int32 Bank = 0;
					for (int32 S = 1; S <= 4 && Bank == 0; ++S)
					{
						const colony::Terrain T = Map.terrain(colony::CellPos{X + Dir * S, Y, 0});
						if (T != colony::Terrain::Water && T != colony::Terrain::ShallowWater)
						{
							Bank = S;
						}
					}
					if (Bank == 0)
					{
						continue;
					}
					bool bOk = true;
					float Lo = 1.0e9f, Hi = -1.0e9f;
					for (int32 S = Bank; S < Bank + 22 && bOk; ++S)
					{
						for (int32 DY = -9; DY <= 7 && bOk; ++DY)
						{
							const colony::CellPos L{X + Dir * S, Y + DY, 0};
							const colony::Terrain T = Map.terrain(L);
							// Rainforest banks are mostly marsh and mud (the 12-14 PC run found no site with soil and sand only).
							bOk = T == colony::Terrain::Soil || T == colony::Terrain::Sand || T == colony::Terrain::Marsh || T == colony::Terrain::Mud;
							const float H = Map.groundHeight(L);
							Lo = FMath::Min(Lo, H);
							Hi = FMath::Max(Hi, H);
						}
					}
					if (bOk && Hi - Lo < BestRise)
					{
						BestRise = Hi - Lo;
						Best.bFound = true;
						Best.Rise = BestRise;
						Best.River = FIntPoint(X + Dir * (Bank - 1), Y);
						Best.Dir = Dir;
					}
				}
			}
		}
		return Best;
	}

	/** Whether shallow water runs anywhere at 0.3 m/s or more, 30 m in from the edges: where the sandbags go later. */
	bool FloodSmokeRuns(const colony::Map& Map)
	{
		for (int32 Y = 30; Y < Map.height() - 30; ++Y)
		{
			for (int32 X = 30; X < Map.width() - 30; ++X)
			{
				const colony::CellPos C{X, Y, 0};
				float Vx = 0.0f, Vy = 0.0f;
				Map.flowAt(C, Vx, Vy);
				if (Map.terrain(C) == colony::Terrain::ShallowWater && Vx * Vx + Vy * Vy > 0.09f)
				{
					return true;
				}
			}
		}
		return false;
	}

	struct FFloodSmokeState
	{
		FFloodSmokePlace Place;
		colony::CellPos Tank;
		colony::CellPos Pool;
		colony::CellPos Pier{-1, -1, 0};
		uint64 RiverVersion = 0;
		double WorstMs = 0.0;
	};
}

void USmokeTestSubsystem::BuildFloodPhases()
{
	const TSharedRef<FFloodSmokeState> State = MakeShared<FFloodSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Water = [this]() { return GetWorld()->GetSubsystem<USimWaterSubsystem>(); };
	const auto MutableSim = [=]() -> colony::Sim*
	{
		USimSubsystem* B = Bridge();
		return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr;
	};
	// Looking from 12 m back over the land, 6 m up, at a point `Along` metres from the river onto the land.
	const auto Frame = [=, this](float Along, float Back, float Up)
	{
		USimSubsystem* B = Bridge();
		if (!B || !B->GetSim() || !State->Place.bFound)
		{
			return;
		}
		const FFloodSmokePlace& P = State->Place;
		const float LX = P.River.X + 0.5f + P.Dir * Along;
		const float LY = P.River.Y + 0.5f;
		const FVector Look = B->SimToWorld(LX, LY, 0);
		const FVector Eye = B->SimToWorld(LX + P.Dir * Back, LY - Back * 0.6f, 0) + FVector(0.0, 0.0, Up * 100.0);
		ViewFrom(Eye, (Look - Eye).Rotation());
	};
	const auto Note = [=, this](const TCHAR* Shot)
	{
		USimWaterSubsystem* W = Water();
		colony::Sim* Sim = MutableSim();
		if (!W || !Sim)
		{
			return;
		}
		const colony::Flood& F = Sim->flood();
		Notes.Add(FString::Printf(TEXT("%s: sim %d flood chunks (%d awake), %d wet cells, %.1f m3; drawn %d chunks, %lld triangles, %lld rebuilds"), Shot,
			static_cast<int32>(F.chunks().size()), static_cast<int32>(F.awakeChunks()), static_cast<int32>(F.wetCells()), F.totalM3(), W->GetFloodChunks(),
			W->GetFloodTriangles(), W->GetFloodRebuilds()));
	};

	FPhase Prepare;
	Prepare.Name = TEXT("_prepare");
	Prepare.WarmupSeconds = 8.0f;
	Prepare.MeasureSeconds = 0.5f;
	Prepare.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		if (!B || !Water() || !Overseer)
		{
			Fail(TEXT("USimSubsystem, USimWaterSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		if (!USimWaterSubsystem::WantsSurface())
		{
			Fail(TEXT("flood: M_Water missing (run the WaterArt commandlet) or Water.Enable is 0"));
		}
		GEngine->Exec(GetWorld(), TEXT("r.SetRes 1920x1080w"));
		B->SetWorldOrigin(FloodSmokeOrigin);
		// The first map with level land by a river and water that runs: which seeds have both changes with the rules the land is made
		// by (27 on 12-30).
		for (const uint64 Seed : {27ull, 5ull, 23ull, 28ull, 41ull, 42ull})
		{
			FSimStartOptions Options;
			Options.Seed = Seed;
			Options.MapSize = 512;
			Options.Scenario = TEXT("CrashlandedRainforest");
			Options.bWorld = true;
			if (!B->StartSim(Options))
			{
				Fail(TEXT("The game's data did not load"));
				return;
			}
			State->Place = FloodSmokeFind(B->GetSim()->map());
			if (State->Place.bFound && State->Place.Rise < 2.5f && FloodSmokeRuns(B->GetSim()->map()))
			{
				Notes.Add(FString::Printf(TEXT("map seed %llu, the land rises and falls %.2f m"), Seed, State->Place.Rise));
				break;
			}
		}
		B->SetSpeed(0);
		Overseer->EnterOverseerMode();
		B->Submit(colony::SetWeatherCommand{"Clear", 96.0f});
		B->StepOnce();
		FloodSmokeSet(TEXT("Sky.Hour"), 10.5f);
		colony::Sim* Sim = MutableSim();
		if (!State->Place.bFound)
		{
			Fail(TEXT("flood: no river with level land beside it on any of the maps tried"));
			return;
		}
		const FFloodSmokePlace& P = State->Place;
		Notes.Add(FString::Printf(TEXT("river cell (%d, %d), land toward %s"), P.River.X, P.River.Y, P.Dir > 0 ? TEXT("+x") : TEXT("-x")));
		// Clear the plants off the land and round it.
		for (int32 S = -4; S < 30; ++S)
		{
			for (int32 DY = -14; DY <= 14; ++DY)
			{
				const colony::CellPos C{P.River.X + P.Dir * S, P.River.Y + DY, 0};
				if (Sim->map().inBounds(C) && Sim->plants().has(C))
				{
					Sim->plants().remove(C);
				}
			}
		}
		// A pool 12 m onto the land and a tank beside it, 3 m nearer the river.
		const int32 PX = P.Dir > 0 ? P.River.X + 12 : P.River.X - 15;
		State->Pool = colony::CellPos{PX, P.River.Y + 2, 0};
		State->Tank = colony::CellPos{PX + (P.Dir > 0 ? -4 : 5), P.River.Y - 2, 0};
		B->Submit(colony::SpawnThingCommand{"SwimmingPool", State->Pool});
		B->Submit(colony::SpawnThingCommand{"WaterTank", State->Tank});
		B->StepOnce();
		B->StepOnce();
	};
	Prepare.Verify = [=, this]()
	{
		colony::Sim* Sim = MutableSim();
		if (!Sim || !State->Place.bFound)
		{
			return;
		}
		const colony::Entity Tank = Sim->map().buildingAt(State->Tank);
		const colony::Entity Pool = Sim->map().buildingAt(State->Pool);
		Notes.Add(FString::Printf(TEXT("tank holds %.2f m3, pool %.2f m3"), Sim->flood().heldBy(Tank), Sim->flood().heldBy(Pool)));
		if (Sim->flood().heldBy(Tank) < 9.0f || Sim->flood().heldBy(Pool) < 30.0f)
		{
			Fail(TEXT("flood: the tank or the pool did not come full"));
		}
	};
	Phases.Add(Prepare);

	FPhase Full;
	Full.Name = TEXT("flood_pool_tank");
	Full.WarmupSeconds = 3.0f;
	Full.MeasureSeconds = 3.0f;
	Full.Setup = [=]() { Frame(10.0f, 14.0f, 6.0f); };
	Full.Verify = [=, this]()
	{
		Note(TEXT("pool and tank"));
		USimWaterSubsystem* W = Water();
		if (!W || W->GetFloodChunks() <= 0 || W->GetFloodTriangles() <= 0)
		{
			Fail(TEXT("flood: the pool's water is not drawn"));
		}
	};
	Phases.Add(Full);

	// The tank bursts: the sim runs at 1x and its ten cubic metres surge out over the ground.
	FPhase Burst;
	Burst.Name = TEXT("flood_burst");
	Burst.WarmupSeconds = 1.5f;
	Burst.MeasureSeconds = 3.0f;
	Burst.ScreenshotAt = 0.2f;
	Burst.Setup = [=]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = MutableSim();
		if (!B || !Sim)
		{
			return;
		}
		B->Submit(colony::DestroyThingCommand{Sim->map().buildingAt(State->Tank)});
		// Four sim seconds of surge stepped here, so the check below holds at any frame rate; then 1x for the pictures.
		for (int32 I = 0; I < 120; ++I)
		{
			B->StepOnce();
		}
		B->SetSpeed(1);
		Frame(10.0f, 12.0f, 5.0f);
	};
	Burst.Verify = [=, this]()
	{
		Note(TEXT("tank burst"));
		colony::Sim* Sim = MutableSim();
		if (!Sim || Sim->flood().wetCells() < 40)
		{
			Fail(TEXT("flood: the burst tank flooded fewer than 40 cells"));
		}
	};
	Phases.Add(Burst);

	FPhase Spread;
	Spread.Name = TEXT("flood_spread");
	Spread.WarmupSeconds = 4.0f;
	Spread.MeasureSeconds = 3.0f;
	Spread.Setup = [=]() { Frame(10.0f, 10.0f, 9.0f); };
	Spread.Verify = [=]() { Note(TEXT("spread")); };
	Phases.Add(Spread);

	// A trench dug from the river 18 m onto the land, 0.6 m under the water table: the river runs in and fills it.
	FPhase Bank;
	Bank.Name = TEXT("flood_bank");
	Bank.WarmupSeconds = 6.0f;
	Bank.MeasureSeconds = 3.0f;
	Bank.Setup = [=]()
	{
		colony::Sim* Sim = MutableSim();
		if (!Sim || !State->Place.bFound)
		{
			return;
		}
		colony::Map& Map = Sim->editMap();
		const FFloodSmokePlace& P = State->Place;
		const float Table = Map.waterSurface(colony::CellPos{P.River.X, P.River.Y, 0});
		// From the water's edge in each row (the bank curves: rows away from the river cell start further back).
		for (int32 S = -4; S <= 19; ++S)
		{
			for (int32 DY = -9; DY <= -6; ++DY)
			{
				const colony::CellPos C{P.River.X + P.Dir * S, P.River.Y + DY, 0};
				if (Map.inBounds(C) && Map.terrain(C) != colony::Terrain::Water && Map.terrain(C) != colony::Terrain::ShallowWater)
				{
					Map.setGroundHeight(C, Table - 0.6f);
				}
			}
		}
		// Twelve sim seconds of inflow stepped here, so the check holds at any frame rate.
		for (int32 I = 0; I < 360; ++I)
		{
			Bridge()->StepOnce();
		}
		Frame(8.0f, 10.0f, 7.0f);
	};
	Bank.Verify = [=, this]()
	{
		Note(TEXT("river let in"));
		colony::Sim* Sim = MutableSim();
		if (!Sim || !State->Place.bFound)
		{
			return;
		}
		const FFloodSmokePlace& P = State->Place;
		const float D = Sim->flood().depth(colony::CellPos{P.River.X + P.Dir * 6, P.River.Y - 7, 0});
		Notes.Add(FString::Printf(TEXT("trench 6 m from the river: %.2f m of water"), D));
		if (D < 0.2f)
		{
			Fail(TEXT("flood: the river did not run into the dug trench"));
		}
	};
	Phases.Add(Bank);

	// River currents (RiverKit, docs/design/flood.md): sandbags set in the river's shallows bend its current, raise a bow
	// wave and shed swirls behind them.
	FPhase Piers;
	Piers.Name = TEXT("river_piers");
	Piers.WarmupSeconds = 6.0f;
	Piers.MeasureSeconds = 3.0f;
	Piers.Setup = [=, this]()
	{
		colony::Sim* Sim = MutableSim();
		if (!Sim || !State->Place.bFound)
		{
			return;
		}
		const colony::RiverModel* Before = Sim->flood().river();
		State->RiverVersion = Before ? Before->version : 0;
		// The flood site's water can be still (a lake bay on seed 42), so the piers go where the river runs fastest:
		// up to three shallow cells (sandbags can't stand in deep water), at least 6 m apart, 30 m in from the edges.
		const colony::Map& Map = Sim->map();
		TArray<colony::CellPos> PierCells;
		for (int32 Pick = 0; Pick < 3; ++Pick)
		{
			float Best = 0.09f;  // 0.3 m/s at least
			colony::CellPos BestCell{-1, -1, 0};
			for (int32 Y = 30; Y < Map.height() - 30; ++Y)
			{
				for (int32 X = 30; X < Map.width() - 30; ++X)
				{
					const colony::CellPos C{X, Y, 0};
					if (Map.terrain(C) != colony::Terrain::ShallowWater || Map.buildingAt(C) != colony::kNoEntity)
					{
						continue;
					}
					float Vx = 0.0f, Vy = 0.0f;
					Map.flowAt(C, Vx, Vy);
					const float SpeedSq = Vx * Vx + Vy * Vy;
					bool bFar = true;
					for (const colony::CellPos& O : PierCells)
					{
						bFar = bFar && (O.x - X) * (O.x - X) + (O.y - Y) * (O.y - Y) >= 36;
					}
					if (bFar && SpeedSq > Best && (PierCells.Num() == 0 || (PierCells[0].x - X) * (PierCells[0].x - X) + (PierCells[0].y - Y) * (PierCells[0].y - Y) <= 400))
					{
						Best = SpeedSq;
						BestCell = C;
					}
				}
			}
			if (BestCell.x < 0)
			{
				break;
			}
			PierCells.Add(BestCell);
			Bridge()->Submit(colony::SpawnThingCommand{"Sandbags", BestCell});
		}
		const int32 Placed = PierCells.Num();
		State->Pier = Placed > 0 ? PierCells[0] : colony::CellPos{-1, -1, 0};
		Bridge()->StepOnce();  // the sandbags exist before the check, at any frame rate
		Notes.Add(FString::Printf(TEXT("river piers: %d sandbags set in the current"), Placed));
		if (Placed == 0)
		{
			State->Pier = colony::CellPos{-1, -1, 0};
		}
		if (Placed > 0)
		{
			const FVector Look = Bridge()->SimToWorld(State->Pier.x + 0.5f, State->Pier.y + 0.5f, 0);
			const FVector Eye = Look + FVector(-600.0, -900.0, 700.0);
			ViewFrom(Eye, (Look - Eye).Rotation());
		}
	};
	Piers.Verify = [=, this]()
	{
		colony::Sim* Sim = MutableSim();
		USimWaterSubsystem* W = Water();
		if (!Sim || !W || !State->Place.bFound)
		{
			return;
		}
		const colony::RiverModel* After = Sim->flood().river();
		Notes.Add(FString::Printf(TEXT("river model version %llu -> %llu, %d swirls shedding"), static_cast<unsigned long long>(State->RiverVersion),
			static_cast<unsigned long long>(After ? After->version : 0), W->GetRiverSwirls()));
		if (State->Pier.x < 0)
		{
			Fail(TEXT("flood: found no shallow river water running at 0.3 m/s or more for the sandbags"));
		}
		else if (!After || After->version == State->RiverVersion)
		{
			Fail(TEXT("flood: sandbags in the river did not remake its currents"));
		}
	};
	Phases.Add(Piers);

	FPhase Off;
	Off.Name = TEXT("flood_off");
	Off.WarmupSeconds = 2.0f;
	Off.MeasureSeconds = 3.0f;
	Off.Setup = [=]() { FloodSmokeSet(TEXT("Water.Flood"), 0.0f); };
	Off.Verify = [=]() { FloodSmokeSet(TEXT("Water.Flood"), 1.0f); };
	Phases.Add(Off);
}
