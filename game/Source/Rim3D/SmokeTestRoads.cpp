// Smoke test `roads` (docs/design/roads.md): a small city block of finished roads on a flat map, drawn by URoadSubsystem:
// a four-lane avenue, a street meeting it in a T junction and crossing a road at a crossroads, a curved street, a
// gravel track and a footpath, with zebra crossings at the junctions. Then a bomb on the street leaves a crater (a hole
// in the drawn road with the crater piece in it) and Repair relays it. Pictures: the junction from above, the street at
// eye level, the crossroads, the crater and the repaired patch.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

#include "BuildingSubsystem.h"
#include "RoadSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Roads.h"
#include "ColonySim/Sim.h"

namespace
{
	const FVector RoadsSmokeOrigin(-1180000.0, 0.0, 0.0);

	struct FRoadsSmokeState
	{
		colony::CellPos Home{128, 128, 0};
		colony::CellPos Junction{0, 0, 0};
		colony::CellPos Crossroads{0, 0, 0};
		colony::CellPos Crater{0, 0, 0};
		int32 HolesBefore = 0;
	};

	/** Every road cell laid at once (plans dropped), as the builders would. */
	void RoadsSmokeLayAll(colony::Sim& Sim)
	{
		for (const int32 Index : Sim.roads().cells())
		{
			const colony::CellPos C = Sim.map().cellAt(Index);
			const colony::Entity Site = Sim.construction().siteAt(C);
			if (Site != colony::kNoEntity)
			{
				std::string Ignored;
				Sim.construction().cancel(Site, Ignored);
			}
			colony::DefId Stuff;
			const colony::DefId Floor = Sim.roads().floorWanted(C, &Stuff);
			if (Floor.valid())
			{
				Sim.floors().set(C, Floor, Stuff);
			}
		}
	}
}

void USmokeTestSubsystem::BuildRoadsPhases()
{
	const TSharedRef<FRoadsSmokeState> State = MakeShared<FRoadsSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Drawn = [this]() { return GetWorld()->GetSubsystem<URoadSubsystem>(); };
	const auto LookAt = [=, this](colony::CellPos Cell, double Metres, double HeadingDegrees, double PitchDegrees, double RaiseMetres)
	{
		const FVector Target = Bridge()->SimToWorld(Cell.x + 0.5f, Cell.y + 0.5f, 0) + FVector(0.0, 0.0, RaiseMetres * 100.0);
		const FRotator Look(-PitchDegrees, HeadingDegrees, 0.0);
		ViewFrom(Target - Look.Vector() * Metres * 100.0, Look);
	};
	const auto Plan = [=, this](const char* RoadKind, std::initializer_list<float> Coords)
	{
		colony::RoadCommand Command;
		Command.kind = RoadKind;
		Command.points = Coords;
		Bridge()->Submit(Command);
		Bridge()->StepOnce();
	};

	// 1. The block: roads planned, laid at once, drawn.
	FPhase Setup;
	Setup.Name = TEXT("roads_setup");
	Setup.WarmupSeconds = 2.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Drawn())
		{
			Fail(TEXT("USimSubsystem or URoadSubsystem did not start"));
			return;
		}
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("Terrain.Roofs")))
		{
			Var->Set(0, ECVF_SetByCode);
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(RoadsSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(15.0f, ECVF_SetByCode);
		}
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		const colony::CellPos Home = Sim->stockpileCell() ? *Sim->stockpileCell() : colony::CellPos{128, 128, 0};
		// The block south-east of the crash, clear of the pods.
		// Kept on the map whatever the crash site (the block reaches 80 m east and 75 m south).
		const float X0 = static_cast<float>(FMath::Clamp(Home.x + 20, 8, Sim->map().width() - 92));
		const float Y0 = static_cast<float>(FMath::Clamp(Home.y + 20, 8, Sim->map().height() - 88));
		State->Home = Home;
		for (int32 Y = FMath::Max(0, static_cast<int32>(Y0) - 12); Y <= static_cast<int32>(Y0) + 90 && Y < Sim->map().height(); ++Y)
		{
			for (int32 X = FMath::Max(0, static_cast<int32>(X0) - 12); X <= static_cast<int32>(X0) + 90 && X < Sim->map().width(); ++X)
			{
				const colony::CellPos C{X, Y, 0};
				if (Sim->plants().has(C) && Sim->defs().get(Sim->plants().defAt(C)).defName() != "Plant_Grass")
				{
					Sim->plants().remove(C);
				}
			}
		}
		// An avenue east-west, a street south from it (T), crossing a road (crossroads), a curved street, a track, a footpath.
		Plan("Avenue", {X0, Y0, X0 + 80.0f, Y0});
		Plan("Street", {X0 + 30.0f, Y0 + 1.0f, X0 + 30.0f, Y0 + 70.0f});
		Plan("Road", {X0 + 5.0f, Y0 + 40.0f, X0 + 70.0f, Y0 + 40.0f});
		Plan("Street", {X0 + 70.0f, Y0 + 40.0f, X0 + 78.0f, Y0 + 55.0f, X0 + 72.0f, Y0 + 75.0f});
		Plan("Track", {X0 + 5.0f, Y0 + 40.0f, X0 + 2.0f, Y0 + 70.0f});
		Plan("Footpath", {X0 + 40.0f, Y0 + 50.0f, X0 + 60.0f, Y0 + 62.0f});
		if (!Sim->roads().any())
		{
			Fail(TEXT("roads_setup: no road was planned (the Roads defs or the Road command)"));
			return;
		}
		RoadsSmokeLayAll(*Sim);
		for (int32 I = 0; I < 3; ++I)
		{
			B->StepOnce();
		}
		State->Junction = colony::CellPos{static_cast<int32>(X0 + 30.0f), static_cast<int32>(Y0), 0};
		State->Crossroads = colony::CellPos{static_cast<int32>(X0 + 30.0f), static_cast<int32>(Y0 + 40.0f), 0};
		State->Crater = colony::CellPos{static_cast<int32>(X0 + 30.0f), static_cast<int32>(Y0 + 22.0f), 0};
		if (UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>())
		{
			Buildings->Refresh();
		}
		B->SetSpeed(1);
		LookAt(State->Junction, 30.0, 60.0, 50.0, 0.0);
	};
	Setup.Verify = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		URoadSubsystem* R = Drawn();
		if (!Sim || !R)
		{
			return;
		}
		int32 Live = 0;
		int32 Complete = 0;
		for (const colony::RoadSegment& S : Sim->roads().segments())
		{
			Live += S.from >= 0 ? 1 : 0;
			Complete += S.from >= 0 && S.complete() ? 1 : 0;
		}
		if (Complete < Live || Live < 6)
		{
			Fail(FString::Printf(TEXT("roads_setup: %d of %d roads finished (want all, at least 6)"), Complete, Live));
		}
		if (R->GetSegmentsDrawn() < Live)
		{
			Fail(FString::Printf(TEXT("roads_setup: %d of %d finished roads drawn"), R->GetSegmentsDrawn(), Live));
		}
		if (R->GetJunctionsDrawn() < 2)
		{
			Fail(FString::Printf(TEXT("roads_setup: %d junctions drawn (want the T and the crossroads)"), R->GetJunctionsDrawn()));
		}
		for (const TCHAR* Surface : {TEXT("road_asphalt"), TEXT("path_slabs"), TEXT("path_concrete"), TEXT("road_gravel")})
		{
			const FString Name = FString::Printf(TEXT("MI_Surface_%s"), Surface);
			if (!LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Surfaces/%s.%s"), *Name, *Name)))
			{
				Fail(FString::Printf(TEXT("roads_setup: %s is not made (the stuff-textures and surface-materials steps)"), *Name));
			}
		}
		Notes.Add(FString::Printf(TEXT("roads_setup: %d roads, %d junctions, %d triangles, %d props"), R->GetSegmentsDrawn(), R->GetJunctionsDrawn(),
			R->GetTriangles(), R->GetPropsPlaced()));
		PhaseNumbers.Add(TEXT("road_triangles"), R->GetTriangles());
		State->HolesBefore = R->GetHolesCut();
	};
	Phases.Add(MoveTemp(Setup));

	// 2. The T junction from above, the way the overseer sees it.
	FPhase Junction;
	Junction.Name = TEXT("roads_junction");
	Junction.WarmupSeconds = 2.0f;
	Junction.MeasureSeconds = 1.0f;
	Junction.Setup = [=]() { LookAt(State->Junction, 34.0, 45.0, 55.0, 0.0); };
	Phases.Add(MoveTemp(Junction));

	// 3. The street at eye level: kerbs, pavements, lines, a zebra crossing.
	FPhase Street;
	Street.Name = TEXT("roads_street");
	Street.WarmupSeconds = 2.0f;
	Street.MeasureSeconds = 1.0f;
	Street.Setup = [=]() { LookAt(colony::CellPos{State->Junction.x - 3, State->Junction.y + 8, 0}, 9.0, 260.0, 12.0, 1.4); };
	Phases.Add(MoveTemp(Street));

	// 4. The crossroads, and the curved street beyond.
	FPhase Cross;
	Cross.Name = TEXT("roads_crossroads");
	Cross.WarmupSeconds = 2.0f;
	Cross.MeasureSeconds = 1.0f;
	Cross.Setup = [=]() { LookAt(State->Crossroads, 28.0, 120.0, 40.0, 0.0); };
	Phases.Add(MoveTemp(Cross));

	// 5. A bomb on the street: a crater, a hole in the drawn road with the crater piece in it.
	FPhase Crater;
	Crater.Name = TEXT("roads_crater");
	Crater.WarmupSeconds = 3.0f;
	Crater.MeasureSeconds = 1.0f;
	Crater.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		// Repair off on that street, so the crater stays for the picture.
		colony::RoadCommand Off;
		Off.action = colony::RoadAction::AutoRepair;
		Off.segment = Sim->roads().segmentAt(State->Crater);
		Off.on = false;
		B->Submit(Off);
		colony::ExplodeCommand Blast;
		Blast.x = State->Crater.x + 0.5f;
		Blast.y = State->Crater.y + 0.5f;
		Blast.radius = 3.5f;
		Blast.damage = 60.0f;
		B->Submit(Blast);
		B->StepOnce();
		B->StepOnce();
		LookAt(State->Crater, 9.0, 200.0, 35.0, 0.0);
	};
	Crater.Verify = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		URoadSubsystem* R = Drawn();
		if (!Sim || !R)
		{
			return;
		}
		if (Sim->roads().craters().empty())
		{
			Fail(TEXT("roads_crater: the bomb left no crater on the street"));
			return;
		}
		if (R->GetHolesCut() <= State->HolesBefore)
		{
			Fail(TEXT("roads_crater: the drawn road has no hole where the crater is"));
		}
		Notes.Add(FString::Printf(TEXT("roads_crater: %d crater(s), %d hole pieces"), static_cast<int32>(Sim->roads().craters().size()), R->GetHolesCut()));
	};
	Phases.Add(MoveTemp(Crater));

	// 6. Repaired: the crater relaid, a patch where it was.
	FPhase Repaired;
	Repaired.Name = TEXT("roads_repaired");
	Repaired.WarmupSeconds = 2.0f;
	Repaired.MeasureSeconds = 1.0f;
	Repaired.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		colony::RoadCommand Repair;
		Repair.action = colony::RoadAction::Repair;
		Repair.segment = Sim->roads().segmentAt(colony::CellPos{State->Crater.x, State->Crater.y - 6, 0});
		B->Submit(Repair);
		B->StepOnce();
		RoadsSmokeLayAll(*Sim);
		B->StepOnce();
		B->StepOnce();
		LookAt(State->Crater, 9.0, 200.0, 35.0, 0.0);
	};
	Repaired.Verify = [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		if (Sim && !Sim->roads().craters().empty())
		{
			Fail(TEXT("roads_repaired: the crater is still there after relaying"));
		}
	};
	Phases.Add(MoveTemp(Repaired));
}
