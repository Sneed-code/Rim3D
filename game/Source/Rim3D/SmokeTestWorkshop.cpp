// Smoke test `workshop`: the pre-made vehicle workshop (data/blueprints/VehicleWorkshop.json, Codex Astra kit) built at
// once on a flat map, looked at from outside and from inside, then a wall blown out to show the parts break and what
// hung on it falls (docs/design/vehicle-workshop.md, docs/design/structure-support.md).
#include "SmokeTest.h"

#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "BuildingSubsystem.h"
#include "FireSubsystem.h"
#include "LevelsSubsystem.h"
#include "OverseerSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "WindowLightSubsystem.h"

#include "ColonySim/Blueprints.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/UpperFloors.h"

namespace
{
	const FVector WorkshopSmokeOrigin(0.0, -700000.0, 0.0);

	struct FWorkshopSmokeState
	{
		colony::SavedBlueprint Kit;
		colony::CellPos Corner;
		int32 Placed = 0;
		int32 Missing = 0;
		FString FirstMissing;
		int32 Collapses = 0;
		int32 Wrecked = 0;
		int32 BuildingsBefore = 0;
		bool bListening = false;
		TArray<colony::Entity> Shutter;
		float ShutterSpread = 0.0f;  // the most two of its cells stood apart
		float ShutterOpen = 0.0f;
	};
}

void USmokeTestSubsystem::BuildWorkshopPhases()
{
	const TSharedRef<FWorkshopSmokeState> State = MakeShared<FWorkshopSmokeState>();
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
	// The camera at `Yaw` round the workshop's middle, `Metres` away, looking down by `Pitch`.
	const auto WorkshopView = [=, this](double Yaw, double Metres, double Pitch, double Lift)
	{
		USimSubsystem* B = Bridge();
		const FVector Target = B->SimToWorld(State->Corner.x + 10.0f, State->Corner.y + 8.0f, 0) + FVector(0.0, 0.0, Lift);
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
		B->SetWorldOrigin(WorkshopSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("morning: the game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		FString Text;
		std::string Error;
		const FString Path = B->GetDataRoot() / TEXT("blueprints") / TEXT("VehicleWorkshop.json");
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
		if (State->Kit.parts.size() < 900)
		{
			Fail(FString::Printf(TEXT("morning: the workshop has only %d parts"), static_cast<int32>(State->Kit.parts.size())));
		}
	});

	// 2. The workshop built at once (as the sim test does), south-west of the map's middle, every other thing there gone.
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
						bOk = Sim->things().spawn(Def, At, 1, Part.rot) != colony::kNoEntity;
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
		B->StepOnce();
		State->BuildingsBefore = CountBuildings();
		Overseer()->EnterOverseerMode();
		Levels()->SetViewLevel(3);
	}, 3.0f, 0.5f, [=]()
	{
		WorkshopView(60.0, 34.0, 22.0, 300.0);
	}, [=, this]()
	{
		if (State->Missing > 0)
		{
			Fail(FString::Printf(TEXT("built: %d parts would not go in (first %s)"), State->Missing, *State->FirstMissing));
		}
		if (!Bridge()->GetSim()->rooms().unsupportedStructures().empty())
		{
			Fail(TEXT("built: some of the workshop has nothing holding it up"));
		}
		if (State->Collapses > 0)
		{
			Fail(FString::Printf(TEXT("built: %d collapses with nothing blown"), State->Collapses));
		}
	});

	// 3. The other side: the roller doors and the yard.
	AddPhase(TEXT("back"), [=]() {}, 1.0f, 0.5f, [=]()
	{
		WorkshopView(-120.0, 32.0, 18.0, 300.0);
	}, [=]() {});

	// 3b. The big roller door told to stay open: the whole of it goes up as one piece (docs/design/doors.md).
	AddPhase(TEXT("shutter"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		const colony::DefId Bay = B->GetSim()->defs().idOf("Things", "WS_D_RollerBay");
		State->Shutter.Reset();
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.def == Bay)
			{
				State->Shutter.Add(View.id);
			}
		}
		if (State->Shutter.Num() < 6)
		{
			Fail(FString::Printf(TEXT("shutter: only %d cells of the big roller door"), State->Shutter.Num()));
			return;
		}
		B->Submit(colony::ThingMarkCommand{State->Shutter[State->Shutter.Num() / 2], colony::ThingMark::DoorStayOpen, true});
		B->SetSpeed(1);
	}, 4.0f, 0.5f, [=, this]()
	{
		WorkshopView(-120.0, 32.0, 18.0, 300.0);
		// Every cell stands as far open as the others, at every frame, half way up too.
		const UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>();
		float Least = 1.0f;
		float Most = 0.0f;
		for (const colony::Entity Cell : State->Shutter)
		{
			const float Shown = Buildings ? Buildings->GetDoorShown(Cell) : -1.0f;
			Least = FMath::Min(Least, Shown);
			Most = FMath::Max(Most, Shown);
		}
		if (Least >= 0.0f)
		{
			State->ShutterSpread = FMath::Max(State->ShutterSpread, Most - Least);
			State->ShutterOpen = FMath::Max(State->ShutterOpen, Least);
		}
	}, [=, this]()
	{
		Bridge()->SetSpeed(0);
		if (State->ShutterSpread > 0.02f)
		{
			Fail(FString::Printf(TEXT("shutter: its cells stood %.2f apart, teeth again"), State->ShutterSpread));
		}
		if (State->ShutterOpen < 0.98f)
		{
			Fail(FString::Printf(TEXT("shutter: told to stay open it only got to %.2f"), State->ShutterOpen));
		}
		const UFireSubsystem* Lamps = GetWorld()->GetSubsystem<UFireSubsystem>();
		const UWindowLightSubsystem* Day = GetWorld()->GetSubsystem<UWindowLightSubsystem>();
		UE_LOG(LogTemp, Display, TEXT("Workshop smoke: %d shutter cells as one, %d lamps of its own, %d daylights through glass and doors"),
			State->Shutter.Num(), Lamps ? Lamps->GetLampSources() : -1, Day ? Day->GetShining() : -1);
		if (Lamps && Lamps->GetLampSources() < 4)
		{
			Fail(TEXT("shutter: the workshop's roof lamps give no light"));
		}
		if (Day && Day->GetShining() < 4)
		{
			Fail(TEXT("shutter: no daylight comes in through the workshop's glass"));
		}
	});

	// 4. Inside: the ground floor with the upper levels cut away.
	AddPhase(TEXT("inside"), [=]()
	{
		Levels()->SetViewLevel(0);
	}, 1.5f, 0.5f, [=]()
	{
		WorkshopView(45.0, 22.0, 48.0, 0.0);
	}, [=]() {});

	// 5. The mezzanine and office level.
	AddPhase(TEXT("upstairs"), [=]()
	{
		Levels()->SetViewLevel(1);
	}, 1.5f, 0.5f, [=]()
	{
		WorkshopView(45.0, 22.0, 48.0, 300.0);
	}, [=]() {});

	// 6. A big blast at the bay's middle column and one on the south wall: parts break, what hung on them falls.
	AddPhase(TEXT("blast"), [=]()
	{
		USimSubsystem* B = Bridge();
		Levels()->SetViewLevel(3);
		const float CX = State->Corner.x + 12.5f;
		B->Submit(colony::ExplodeCommand{CX, State->Corner.y + 3.5f, 3.5f, 2000.0f});
		B->Submit(colony::ExplodeCommand{State->Corner.x + 6.5f, State->Corner.y + 0.5f, 3.0f, 2000.0f});
		B->SetSpeed(1);
	}, 6.0f, 0.5f, [=]()
	{
		WorkshopView(60.0, 34.0, 22.0, 300.0);
	}, [=, this]()
	{
		Bridge()->SetSpeed(0);
		const int32 After = CountBuildings();
		UE_LOG(LogTemp, Display, TEXT("Workshop smoke: %d placed, %d buildings before the blast, %d after, %d wrecked, %d collapses"), State->Placed, State->BuildingsBefore, After, State->Wrecked, State->Collapses);
		if (After >= State->BuildingsBefore)
		{
			Fail(TEXT("blast: nothing of the workshop broke"));
		}
		if (State->Collapses == 0)
		{
			Fail(TEXT("blast: nothing fell after the column went"));
		}
	});

	// 7. The wreck from close by.
	AddPhase(TEXT("wreck"), [=]() {}, 1.5f, 0.5f, [=]()
	{
		WorkshopView(80.0, 20.0, 30.0, 200.0);
	}, [=]() {});
}
