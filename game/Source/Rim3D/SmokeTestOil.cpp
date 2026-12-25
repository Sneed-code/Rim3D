// Smoke test `oil` (docs/design/oil.md): a whole works on a flat map, laid out as tools/oil/works.py draws it: three pump jacks on
// a field, a pond and its pump, raised and underground pipes, refinery, depot, gas and power. Pictures: the works from afar, the
// field, the refinery, the pipes, then a broken crude oil pipe spewing and burning.
#include "SmokeTest.h"

#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"

#include "BuildingSubsystem.h"
#include "OilSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Map.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector OilSmokeOrigin(-1180000.0, 0.0, 0.0);

	struct FOilSmokePart
	{
		const char* Def;
		int32 X;
		int32 Y;
		colony::Rot4 Rot;
	};
	struct FOilSmokeRun
	{
		int32 X0;
		int32 Y0;
		int32 X1;
		int32 Y1;
	};
	const FOilSmokePart OilSmokeParts[] = {
		{"OilRefinery", 0, 0, colony::Rot4::North}, {"PumpJack", -32, -2, colony::Rot4::North}, {"PumpJack", -24, -1, colony::Rot4::North},
		{"PumpJack", -28, -11, colony::Rot4::South}, {"CrudeTank", -18, -1, colony::Rot4::North}, {"WaterPump", -10, 12, colony::Rot4::North},
		{"FuelTank", 15, -5, colony::Rot4::North}, {"FuelTankSmall", 22, 2, colony::Rot4::North}, {"FuelPump", 26, 2, colony::Rot4::North},
		{"GasTank", 11, 6, colony::Rot4::North}, {"GasPowerPlant", 17, 10, colony::Rot4::North},
		{"PipePost", -13, -3, colony::Rot4::East}, {"PipePost", -7, -3, colony::Rot4::East},
		{"PipeUnderground", -10, 9, colony::Rot4::South}, {"PipeUnderground", -10, 6, colony::Rot4::North},
		{"PipeValve", -1, 1, colony::Rot4::East}, {"PipeValve", -1, 4, colony::Rot4::East}, {"PipeValve", 9, 1, colony::Rot4::East},
		{"PipeValve", 9, 4, colony::Rot4::East}, {"PipeValve", -10, 11, colony::Rot4::North}, {"PipeValve", 24, 1, colony::Rot4::East},
		// Power without fuel beside whatever needs it.
		{"PowerConduit", -33, 0, colony::Rot4::North}, {"VanometricPowerCell", -34, 0, colony::Rot4::North},
		{"PowerConduit", -21, 0, colony::Rot4::North}, {"VanometricPowerCell", -20, 0, colony::Rot4::North},
		{"PowerConduit", -29, -8, colony::Rot4::North}, {"VanometricPowerCell", -30, -8, colony::Rot4::North},
		{"PowerConduit", 3, -1, colony::Rot4::North}, {"VanometricPowerCell", 3, -3, colony::Rot4::North},
		{"PowerConduit", -8, 13, colony::Rot4::North}, {"VanometricPowerCell", -7, 13, colony::Rot4::North}};
	const FOilSmokeRun OilSmokeRuns[] = {{-31, -3, -14, -3}, {-27, -4, -27, -4}, {-23, -2, -23, -2}, {-16, -2, -16, -2}, {-6, -3, -4, -3}, {-4, -3, -4, 1},
		{-4, 1, -1, 1}, {-10, 11, -10, 10}, {-10, 5, -10, 4}, {-10, 4, -1, 4}, {9, 1, 26, 1}, {17, 0, 17, 0}, {9, 4, 13, 4}, {13, 5, 13, 5}, {13, 11, 16, 11}};

	struct FOilSmokeState
	{
		colony::CellPos At{0, 0, 0};
		int32 MostDrops = 0;
		int32 MostFlames = 0;
		float Flow = 0.0f;
	};
}

void USmokeTestSubsystem::BuildOilPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FOilSmokeState> State = MakeShared<FOilSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto View = [=, this](FVector From, FVector To)
	{
		const FVector Base = Bridge()->SimToWorld(static_cast<float>(State->At.x), static_cast<float>(State->At.y), 0);
		ViewFrom(Base + From * 100.0, ((To - From).Rotation()));
	};
	const auto Watch = [=, this]()
	{
		if (const UOilSubsystem* Oil = GetWorld()->GetSubsystem<UOilSubsystem>())
		{
			State->MostDrops = FMath::Max(State->MostDrops, Oil->GetStats().Drops);
			State->MostFlames = FMath::Max(State->MostFlames, Oil->GetFlames().Num());
		}
		for (const colony::ThingView& Thing : Bridge()->GetCurrentSnapshot().things)
		{
			State->Flow = FMath::Max(State->Flow, Thing.oilFlow);
		}
	};

	FPhase Setup;
	Setup.Name = TEXT("oil_works");
	Setup.WarmupSeconds = 6.0f;
	Setup.MeasureSeconds = 2.0f;
	Setup.ScreenshotAt = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(OilSmokeOrigin);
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
		State->At = colony::CellPos{130, 60, 0};
		const colony::CellPos At = State->At;
		for (int32 Y = At.y - 16; Y <= At.y + 34; ++Y)
		{
			for (int32 X = At.x - 40; X <= At.x + 34; ++X)
			{
				const colony::CellPos C{X, Y, 0};
				if (!Sim->map().inBounds(C))
				{
					continue;
				}
				if (Sim->plants().has(C) && Sim->defs().get(Sim->plants().defAt(C)).defName() != "Plant_Grass")
				{
					Sim->plants().remove(C);
				}
				if (Y >= At.y + 15 && Y <= At.y + 27 && X >= At.x - 20 && X <= At.x)
				{
					Sim->plants().remove(C);
					Sim->editMap().setTerrain(C, colony::Terrain::Water);
				}
			}
		}
		uint32 Seed = 0x31A7u;
		for (const FVector2D& Well : {FVector2D(-30.5, 4.5), FVector2D(-22.5, 5.5), FVector2D(-26.5, -10.5)})
		{
			Seed = Seed * 1664525u + 1013904223u;
			Sim->oil().addPatch(colony::TarPatch{static_cast<float>(At.x + Well.X), static_cast<float>(At.y + Well.Y), 2.4f, Seed});
		}
		for (const FOilSmokePart& Part : OilSmokeParts)
		{
			Sim->things().spawn(Part.Def, colony::CellPos{At.x + Part.X, At.y + Part.Y, 0}, 1, Part.Rot);
		}
		for (const FOilSmokeRun& Run : OilSmokeRuns)
		{
			for (int32 Y = Run.Y0; Y <= Run.Y1; ++Y)
			{
				for (int32 X = Run.X0; X <= Run.X1; ++X)
				{
					const colony::CellPos C{At.x + X, At.y + Y, 0};
					if (Sim->map().buildingAt(C) == colony::kNoEntity)
					{
						Sim->things().spawn("Pipe", C, 1, colony::Rot4::North);
					}
				}
			}
		}
		for (int32 I = 0; I < 1200; ++I)
		{
			B->StepOnce();
		}
		B->SetSpeed(1);
		View(FVector(-7.0, 47.0, 17.0), FVector(-3.0, 0.0, 1.5));
	};
	Setup.OnFrame = Watch;
	Setup.Verify = [=, this]()
	{
		const UOilSubsystem* Oil = GetWorld()->GetSubsystem<UOilSubsystem>();
		if (!Oil)
		{
			Fail(TEXT("oil_works: UOilSubsystem did not start"));
			return;
		}
		const FOilStats& Stats = Oil->GetStats();
		if (Stats.Pipes < 70 || Stats.Pieces < Stats.Pipes)
		{
			Fail(FString::Printf(TEXT("oil_works: %d pipes drawn as %d pieces"), Stats.Pipes, Stats.Pieces));
		}
		if (Stats.MissingMeshes > 0)
		{
			Fail(FString::Printf(TEXT("oil_works: %d pipe pieces have no model (the codex-models and codex-art steps)"), Stats.MissingMeshes));
		}
		if (Stats.Patches < 3)
		{
			Fail(FString::Printf(TEXT("oil_works: %d tar pools drawn"), Stats.Patches));
		}
		if (State->Flow < 0.2f)
		{
			Fail(TEXT("oil_works: no machine works"));
		}
		const colony::Sim* Sim = Bridge()->GetSim();
		for (const char* DefName : {"PumpJack", "WaterPump", "OilRefinery", "CrudeTank", "FuelTank", "FuelTankSmall", "GasTank", "GasPowerPlant", "FuelPump"})
		{
			const std::string Mesh = Sim->defs().get(Sim->defs().idOf("Things", DefName)).text("visual.mesh");
			if (!StaticLoadObject(UStaticMesh::StaticClass(), nullptr, UTF8_TO_TCHAR(Mesh.c_str())))
			{
				Fail(FString::Printf(TEXT("oil_works: %s's model is not made"), UTF8_TO_TCHAR(DefName)));
			}
		}
		const UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
		if (Buildings && Buildings->GetMovingPartsAnimated() < 15)
		{
			Fail(FString::Printf(TEXT("oil_works: %d pump jack parts move, not 15"), Buildings->GetMovingPartsAnimated()));
		}
		PhaseNumbers.Add(TEXT("pipe_pieces"), Stats.Pieces);
	};
	Phases.Add(MoveTemp(Setup));

	const auto Look = [&](const TCHAR* Name, FVector From, FVector To)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.WarmupSeconds = 2.0f;
		Phase.MeasureSeconds = 1.0f;
		Phase.ScreenshotAt = 0.5f;
		Phase.Setup = [=]() { View(From, To); };
		Phase.OnFrame = Watch;
		Phases.Add(MoveTemp(Phase));
	};
	Look(TEXT("oil_field"), FVector(-20.5, 17.5, 1.75), FVector(-27.0, 0.0, 1.9));
	Look(TEXT("oil_tar"), FVector(-20.0, 9.0, 1.6), FVector(-22.9, 4.9, 0.55));
	Look(TEXT("oil_refinery"), FVector(1.5, 24.5, 1.75), FVector(4.4, 3.0, 4.0));
	Look(TEXT("oil_pipes"), FVector(-3.2, 8.3, 1.7), FVector(-1.8, 1.4, 0.5));
	Look(TEXT("oil_depot"), FVector(27.5, 12.0, 1.75), FVector(16.0, 0.0, 1.9));

	FPhase Leak;
	Leak.Name = TEXT("oil_leak");
	Leak.WarmupSeconds = 1.0f;
	Leak.MeasureSeconds = 2.0f;
	Leak.ScreenshotAt = 0.5f;
	Leak.Setup = [=, this]()
	{
		colony::Sim* Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
		const colony::Entity Pipe = Sim->map().buildingAt(colony::CellPos{State->At.x - 19, State->At.y - 3, 0});
		if (Pipe != colony::kNoEntity)
		{
			Sim->oil().onDestroy(Pipe);
			Sim->things().destroy(Pipe);
		}
		State->MostDrops = 0;
		View(FVector(-20.5, 1.5, 1.7), FVector(-18.8, -3.0, 0.5));
	};
	Leak.OnFrame = Watch;
	Leak.Verify = [=, this]()
	{
		if (State->MostDrops < 20)
		{
			Fail(FString::Printf(TEXT("oil_leak: a broken crude oil pipe showed %d drops"), State->MostDrops));
		}
	};
	Phases.Add(MoveTemp(Leak));

	FPhase Burn;
	Burn.Name = TEXT("oil_fire");
	Burn.WarmupSeconds = 3.0f;
	Burn.MeasureSeconds = 3.0f;
	Burn.ScreenshotAt = 1.5f;
	Burn.Setup = [=, this]()
	{
		colony::Sim* Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
		State->MostFlames = 0;
		Sim->fire().ignite(colony::CellPos{State->At.x - 19, State->At.y - 3, 0}, 1.0f);
		View(FVector(-22.0, 6.0, 1.8), FVector(-18.8, -3.0, 0.9));
	};
	Burn.OnFrame = Watch;
	Burn.Verify = [=, this]()
	{
		Notes.Add(FString::Printf(TEXT("oil_fire: up to %d jets of flame"), State->MostFlames));
	};
	Phases.Add(MoveTemp(Burn));
}
