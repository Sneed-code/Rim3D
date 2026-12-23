// Smoke test `starport`: the pre-made star port (data/blueprints/StarPort.json, Codex Astra 6.3 kit) built at once on a
// flat map, looked at from the reference picture's angle and from inside, a flying machine made at its bench and parked
// on the pad, then the pad and the control building blown up to show the pieces break (docs/design/star-port.md).
#include "SmokeTest.h"

#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "LevelsSubsystem.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Blueprints.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Things.h"
#include "ColonySim/UpperFloors.h"

namespace
{
	const FVector StarPortSmokeOrigin(0.0, -760000.0, 0.0);

	struct FStarPortSmokeState
	{
		colony::SavedBlueprint Kit;
		colony::CellPos Corner;
		int32 Placed = 0;
		int32 Missing = 0;
		FString FirstMissing;
		int32 Collapses = 0;
		int32 Wrecked = 0;
		int32 BuildingsBefore = 0;
		colony::Entity Bench = colony::kNoEntity;
	};
}

void USmokeTestSubsystem::BuildStarPortPhases()
{
	const TSharedRef<FStarPortSmokeState> State = MakeShared<FStarPortSmokeState>();
	const auto AddPhase = [this](const TCHAR* Name, TFunction<void()> Setup, float Warm, float Measure, TFunction<void()> EveryFrame, TFunction<void()> Check)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = Warm;
		Phase.MeasureSeconds = Measure;
		Phase.OnFrame = MoveTemp(EveryFrame);
		Phase.Verify = MoveTemp(Check);
		Phases.Add(MoveTemp(Phase));
	};
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Levels = [this]() { return GetWorld()->GetSubsystem<ULevelsSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	// The camera at `Yaw` round the port's middle, `Metres` away, looking down by `Pitch`.
	const auto PortView = [=, this](double Yaw, double Metres, double Pitch, double Lift)
	{
		USimSubsystem* B = Bridge();
		const FVector Target = B->SimToWorld(State->Corner.x + 12.5f, State->Corner.y + 9.0f, 0) + FVector(0.0, 0.0, Lift);
		const FRotator Look(-Pitch, Yaw, 0.0);
		ViewFrom(Target - Look.Vector() * Metres * 100.0, Look);
	};
	const auto CountBuildings = [=]()
	{
		const colony::Map& Map = Bridge()->GetSim()->map();
		int32 Count = 0;
		for (int32 L = 0; L < 4; ++L)
		{
			for (int32 Y = 0; Y < State->Kit.sizeY; ++Y)
			{
				for (int32 X = 0; X < State->Kit.sizeX; ++X)
				{
					Count += Map.buildingAt(colony::CellPos{State->Corner.x + X, State->Corner.y + Y, L}) != colony::kNoEntity ? 1 : 0;
				}
			}
		}
		return Count;
	};

	// 1. A flat map with the Crashlanded start, run on to the morning so the pictures are lit; the kit read.
	AddPhase(TEXT("morning"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Levels() || !Overseer() || !Prot())
		{
			Fail(TEXT("morning: a subsystem did not start (sim, levels, overseer or protagonist)"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(StarPortSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("morning: the game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		FString Text;
		std::string Error;
		const FString Path = B->GetDataRoot() / TEXT("blueprints") / TEXT("StarPort.json");
		if (!FFileHelper::LoadFileToString(Text, *Path) || !colony::blueprintFromJson(std::string(TCHAR_TO_UTF8(*Text)), State->Kit, Error))
		{
			Fail(FString::Printf(TEXT("morning: could not read %s (%s)"), *Path, UTF8_TO_TCHAR(Error.c_str())));
			return;
		}
		// To the morning at once (no frame-rate dependence: a slow PC frame no longer leaves the pictures in the dark).
		colony::Sim* MorningSim = const_cast<colony::Sim*>(B->GetSim());
		for (int32 Chunk = 0; MorningSim->time().hourOfDay() < 10 && Chunk < 200; ++Chunk)
		{
			MorningSim->stepMany(600);
		}
		B->OnSimEvent.AddLambda([State](const colony::Event& Event)
		{
			if (Event.type == colony::EventType::RoofCollapsed)
			{
				++State->Collapses;
			}
			else if (Event.type == colony::EventType::BuildingWrecked)
			{
				++State->Wrecked;
			}
		});
	}, 8.0f, 0.5f, [=]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !B->GetSim())
		{
			return;
		}
		const double Start = FPlatformTime::Seconds();
		for (int32 Count = 0; B->GetSim()->time().hourOfDay() < 10 && Count < 400 && FPlatformTime::Seconds() - Start < 0.03; ++Count)
		{
			B->StepOnce();
		}
	}, [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (B && B->GetSim() && B->GetSim()->time().hourOfDay() < 10)
		{
			Fail(FString::Printf(TEXT("morning: the sim only got to %02d:00"), B->GetSim()->time().hourOfDay()));
		}
		if (State->Kit.parts.size() < 600 || State->Kit.research != "FlyingMachines")
		{
			Fail(FString::Printf(TEXT("morning: the star port has only %d parts, or no research"), static_cast<int32>(State->Kit.parts.size())));
		}
	});

	// 2. The port built at once, south-west of the map's middle, every other thing there gone.
	AddPhase(TEXT("built"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		const int32 Half = Sim->map().width() / 2;
		State->Corner = colony::CellPos{Half - 26, Half - 20, 0};
		for (const auto [E, Pos, Kind] : Sim->things().registry().view<const colony::Position, const colony::Thing>().each())
		{
			(void)Kind;
			const int32 CX = FMath::FloorToInt32(Pos.x);
			const int32 CY = FMath::FloorToInt32(Pos.y);
			const bool bInWay = CX >= State->Corner.x - 3 && CX <= State->Corner.x + State->Kit.sizeX + 2 &&
				CY >= State->Corner.y - 3 && CY <= State->Corner.y + State->Kit.sizeY + 2;
			if (bInWay && Sim->things().spawned(E))
			{
				B->Submit(colony::DestroyThingCommand{E});
			}
		}
		B->StepOnce();
		const colony::DefDatabase& Defs = Sim->defs();
		colony::Map& Map = const_cast<colony::Map&>(Sim->map());
		for (int32 Level = 0; Level < 4; ++Level)
		{
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				for (const colony::BlueprintPart& Part : State->Kit.parts)
				{
					if (Part.level != Level || Part.floor)
					{
						continue;
					}
					const colony::DefId Def = Defs.idOf("Things", Part.def);
					if (!Def.valid())
					{
						++State->Missing;
						continue;
					}
					const bool bFloor = Defs.get(Def).flag("building.upperFloor");
					if (bFloor != (Pass == 0))
					{
						continue;
					}
					const colony::CellPos At{State->Corner.x + Part.x, State->Corner.y + Part.y, Part.level};
					bool bOk = false;
					if (bFloor)
					{
						bOk = Sim->upperFloors().lay(At, nullptr);
						if (bOk)
						{
							Map.setUpperFloorStyle(At, Def);
						}
					}
					else
					{
						const colony::Entity Made = Sim->things().spawn(Def, At, 1, Part.rot);
						bOk = Made != colony::kNoEntity;
						if (bOk && Part.def == "SP_P_FabBench")
						{
							State->Bench = Made;
						}
					}
					if (bOk)
					{
						++State->Placed;
					}
					else if (++State->Missing == 1)
					{
						State->FirstMissing = FString::Printf(TEXT("%s at %d,%d,%d"), UTF8_TO_TCHAR(Part.def.c_str()), At.x, At.y, At.level);
					}
				}
				Sim->rooms().update();
			}
		}
		for (const colony::BlueprintPart& Part : State->Kit.parts)
		{
			const colony::DefId Terrain = Part.floor ? Defs.idOf("Terrain", Part.def) : colony::DefId{};
			if (Terrain.valid() && Part.level == 0)
			{
				Sim->floors().set(colony::CellPos{State->Corner.x + Part.x, State->Corner.y + Part.y, 0}, Terrain);
			}
		}
		B->StepOnce();
		State->BuildingsBefore = CountBuildings();
		Overseer()->EnterOverseerMode();
		Levels()->SetViewLevel(3);
	}, 3.0f, 0.5f, [=]()
	{
		PortView(215.0, 30.0, 20.0, 200.0);
	}, [=, this]()
	{
		if (State->Missing > 0)
		{
			Fail(FString::Printf(TEXT("built: %d parts would not go in (first %s)"), State->Missing, *State->FirstMissing));
		}
		if (!Bridge()->GetSim()->rooms().unsupportedStructures().empty())
		{
			Fail(TEXT("built: some of the star port has nothing holding it up"));
		}
		if (State->Collapses > 0)
		{
			Fail(FString::Printf(TEXT("built: %d collapses with nothing blown"), State->Collapses));
		}
		if (State->Bench == colony::kNoEntity)
		{
			Fail(TEXT("built: the fabrication bench is missing"));
		}
	});

	// 3. The other sides: the hangar roller door and the pad from the building's roof edge.
	AddPhase(TEXT("back"), [=]() {}, 1.0f, 0.5f, [=]()
	{
		PortView(35.0, 30.0, 20.0, 200.0);
	}, [=]() {});
	AddPhase(TEXT("pad"), [=]() {}, 1.0f, 0.5f, [=]()
	{
		PortView(270.0, 18.0, 12.0, 150.0);
	}, [=]() {});

	// 4. Inside the control building with the roof cut away: consoles, racks, the fabrication bench.
	AddPhase(TEXT("inside"), [=]()
	{
		Levels()->SetViewLevel(0);
	}, 1.5f, 0.5f, [=, this]()
	{
		USimSubsystem* B = Bridge();
		const FVector Target = B->SimToWorld(State->Corner.x + 21.0f, State->Corner.y + 10.5f, 0);
		const FRotator Look(-55.0, 215.0, 0.0);
		ViewFrom(Target - Look.Vector() * 1300.0, Look);
	}, [=]() {});

	// 5. A shuttle made at the bench (god mode skips the work): it stands parked in the pad's middle.
	AddPhase(TEXT("made"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		Levels()->SetViewLevel(3);
		colony::GodModeCommand On;
		On.action = colony::GodModeAction::On;
		B->Submit(On);
		colony::GodModeCommand Make;
		Make.action = colony::GodModeAction::Make;
		Make.building = State->Bench;
		Make.recipe = "MakeShuttleFlyer";
		B->Submit(Make);
		B->StepOnce();
		if (B->GetSim()->starPorts().made() == 0)
		{
			Fail(TEXT("made: the bench could not make a shuttle"));
		}
		B->SetSpeed(1);
	}, 3.0f, 0.5f, [=]()
	{
		PortView(215.0, 34.0, 24.0, 200.0);
	}, [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		colony::StarPad Pad;
		const bool bPad = Sim->starPorts().padOf(State->Bench, Pad);
		const colony::Aircraft* On = bPad ? Sim->starPorts().onPad(Pad) : nullptr;
		if (!bPad || Pad.cells < 256)
		{
			Fail(FString::Printf(TEXT("made: the bench has no full pad (%d cells)"), Pad.cells));
		}
		else if (On == nullptr || On->phase != colony::AircraftPhase::Parked)
		{
			Fail(TEXT("made: no shuttle stands parked on the pad"));
		}
		Bridge()->SetSpeed(0);
	});

	// 6. Blasts on the pad's edge and the control building's west wall: slabs, wall panels and glass break.
	AddPhase(TEXT("blast"), [=]()
	{
		USimSubsystem* B = Bridge();
		B->Submit(colony::ExplodeCommand{State->Corner.x + 18.5f, State->Corner.y + 12.5f, 3.0f, 2000.0f});
		B->Submit(colony::ExplodeCommand{State->Corner.x + 2.5f, State->Corner.y + 2.5f, 3.0f, 2000.0f});
		B->SetSpeed(1);
	}, 6.0f, 0.5f, [=]()
	{
		PortView(215.0, 30.0, 20.0, 200.0);
	}, [=, this]()
	{
		Bridge()->SetSpeed(0);
		const int32 After = CountBuildings();
		UE_LOG(LogTemp, Display, TEXT("Star port smoke: %d placed, %d buildings before the blast, %d after, %d wrecked, %d collapses"), State->Placed, State->BuildingsBefore, After, State->Wrecked, State->Collapses);
		if (After >= State->BuildingsBefore || State->Wrecked == 0)
		{
			Fail(TEXT("blast: nothing of the star port broke"));
		}
	});

	// 7. The damage from close by.
	AddPhase(TEXT("wreck"), [=]() {}, 1.5f, 0.5f, [=]()
	{
		PortView(250.0, 16.0, 26.0, 150.0);
	}, [=]() {});
}
