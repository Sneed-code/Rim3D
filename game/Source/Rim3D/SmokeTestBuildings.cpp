// Smoke test `buildings` (task U4): the sim's buildings, blueprints, frames, doors and items drawn by UBuildingSubsystem, in the game, offscreen.
#include "SmokeTest.h"

#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include "BuildingSubsystem.h"
#include "PropAnims.h"
#include "SimSubsystem.h"
#include "WreckSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Things.h"
#include "ColonySim/Topple.h"

#include <string>
#include <vector>

namespace
{
	const FVector BuildingsSmokeOrigin(-600000.0, 0.0, 0.0);

	/** Sim steps for this frame: `AtLeast` (what a fast PC's frame always did), more on a long frame so a slow PC (5-35 fps)
	 *  gets as many steps a second as a 50 fps one; capped so one hitch can't stall the frame. */
	int32 BuildingsSmokeSteps(const UWorld* World, int32 AtLeast)
	{
		const float Delta = World ? World->GetDeltaSeconds() : 0.0f;
		return FMath::Clamp(FMath::RoundToInt(Delta * 50.0f * static_cast<float>(AtLeast)), AtLeast, AtLeast * 10);
	}

	// The room: 6 x 5 cells of wall around 4 x 3 of floor, a door in the south wall.
	constexpr int32 RoomW = 6;
	constexpr int32 RoomH = 5;

	struct FBuildingsSmokeState
	{
		bool bListening = false;
		int32 FailedCommands = 0;
		FString FirstFailure;
		colony::CellPos Room;  // the south-west corner wall
		bool bRoomFound = false;
		colony::CellPos WreckCell;
		int32 Expected = 0;  // buildings placed
		colony::CellPos StackCell[2];
		int32 StackInstancesBefore = 0;
		bool bStackPlaced = false;
		float MaxDoorShown = 0.0f;
		float MaxLeafCm = 0.0f;
		colony::Entity Door = colony::kNoEntity;
		colony::Entity Walker = colony::kNoEntity;
		bool bDoorOrdered = false;
		bool bArrived = false;
		bool bDoorOpened = false;
		TArray<FString> DoorLog;
	};

	void BuildingsSmokeSetRoofs(int32 Mode)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("Terrain.Roofs")))
		{
			Var->Set(Mode, ECVF_SetByCode);
		}
	}

	bool BuildingsSmokeFree(const colony::Map& Map, int32 X, int32 Y)
	{
		const colony::CellPos Cell{X, Y, 0};
		return Map.inBounds(Cell) && Map.terrain(Cell) == colony::Terrain::Soil && Map.buildingAt(Cell) == colony::kNoEntity && Map.groundWalkable(Cell);
	}

	/** A rectangle of open, level soil near `Near`: its south-west corner. It keeps clear of the `Avoid` cells (and a margin of 3 around them). */
	bool BuildingsSmokeFindRect(const colony::Map& Map, colony::CellPos Near, int32 W, int32 H, colony::CellPos& Out, const colony::CellPos* Avoid = nullptr, int32 AvoidCount = 0)
	{
		for (int32 R = 5; R <= 45; ++R)
		{
			for (int32 DY = -R; DY <= R; ++DY)
			{
				for (int32 DX = -R; DX <= R; ++DX)
				{
					if (FMath::Max(FMath::Abs(DX), FMath::Abs(DY)) != R)
					{
						continue;
					}
					const int32 X0 = Near.x + DX;
					const int32 Y0 = Near.y + DY;
					bool bOk = true;
					for (int32 A = 0; A < AvoidCount && bOk; ++A)
					{
						bOk = Avoid[A].x < X0 - 4 || Avoid[A].x > X0 + W + 3 || Avoid[A].y < Y0 - 4 || Avoid[A].y > Y0 + H + 3;
					}
					float Low = 1.0e9f;
					float High = -1.0e9f;
					for (int32 Y = Y0 - 1; Y <= Y0 + H && bOk; ++Y)
					{
						for (int32 X = X0 - 1; X <= X0 + W && bOk; ++X)
						{
							bOk = BuildingsSmokeFree(Map, X, Y);
							if (bOk)
							{
								Low = FMath::Min(Low, Map.groundHeight(X, Y));
								High = FMath::Max(High, Map.groundHeight(X, Y));
							}
						}
					}
					if (bOk && High - Low < 0.5f)
					{
						Out = colony::CellPos{X0, Y0, 0};
						return true;
					}
				}
			}
		}
		return false;
	}
}

void USmokeTestSubsystem::BuildBuildingsPhases()
{
	const TSharedRef<FBuildingsSmokeState> State = MakeShared<FBuildingsSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Drawn = [this]() { return GetWorld()->GetSubsystem<UBuildingSubsystem>(); };
	const auto SimOf = [=, this]() -> colony::Sim* { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };
	const auto Home = [=, this]() -> colony::CellPos
	{
		const colony::Sim* Sim = SimOf();
		return Sim && Sim->stockpileCell() ? *Sim->stockpileCell() : colony::CellPos{128, 128, 0};
	};
	const auto LookAt = [=, this](colony::CellPos Cell, double Metres, double HeadingDegrees, double PitchDegrees, double RaiseMetres = 0.0, float OffsetX = 0.5f, float OffsetY = 0.5f)
	{
		USimSubsystem* B = Bridge();
		const FVector Target = B->SimToWorld(Cell.x + OffsetX, Cell.y + OffsetY, 0) + FVector(0.0, 0.0, RaiseMetres * 100.0);
		const FRotator Look(-PitchDegrees, HeadingDegrees, 0.0);
		ViewFrom(Target - Look.Vector() * Metres * 100.0, Look);
	};
	const auto Cell = [State](int32 DX, int32 DY) { return colony::CellPos{State->Room.x + DX, State->Room.y + DY, 0}; };
	const auto Listen = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (State->bListening || !B)
		{
			return;
		}
		State->bListening = true;
		B->OnSimEvent.AddLambda([State](const colony::Event& Event)
		{
			if (Event.type == colony::EventType::CommandFailed)
			{
				++State->FailedCommands;
				if (State->FirstFailure.IsEmpty())
				{
					State->FirstFailure = UTF8_TO_TCHAR(Event.message.c_str());
				}
			}
		});
	};
	const auto WorkAllDay = [=, this]()
	{
		USimSubsystem* B = Bridge();
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Pawn)
			{
				for (int32 Hour = 0; Hour < 24; ++Hour)
				{
					B->Submit(colony::SetScheduleCommand{View.id, Hour, colony::ScheduleKind::Work});
				}
			}
		}
	};
	// What is drawn must match what the snapshot says, kind by kind.
	const auto CheckMatches = [=, this](const TCHAR* Phase)
	{
		UBuildingSubsystem* Buildings = Drawn();
		USimSubsystem* B = Bridge();
		if (!Buildings || !B || !Buildings->IsBuilt())
		{
			Fail(FString::Printf(TEXT("%s: the building subsystem was not built"), Phase));
			return;
		}
		Buildings->Refresh();
		int32 Built = 0, Frames = 0, Blueprints = 0, Items = 0;
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Item)
			{
				++Items;
			}
			else if (View.category == colony::ThingCategory::Building)
			{
				Built += View.stage == colony::ConstructionStage::Built ? 1 : 0;
				Frames += View.stage == colony::ConstructionStage::Frame ? 1 : 0;
				Blueprints += View.stage == colony::ConstructionStage::Blueprint ? 1 : 0;
			}
		}
		const FBuildingStats& Stats = Buildings->GetStats();
		if (Stats.Built != Built || Stats.Frames != Frames || Stats.Blueprints != Blueprints || Stats.Items != Items)
		{
			Fail(FString::Printf(TEXT("%s: drawn built/frames/blueprints/items %d/%d/%d/%d but the snapshot has %d/%d/%d/%d"), Phase, Stats.Built, Stats.Frames, Stats.Blueprints,
				Stats.Items, Built, Frames, Blueprints, Items));
		}
		// Every blueprint is a ghost, every frame has its ghost too; every built thing and every item has at least one instance.
		if (Buildings->GetGhostInstances() != Blueprints + Frames)
		{
			Fail(FString::Printf(TEXT("%s: %d ghost instances for %d blueprints and %d frames"), Phase, Buildings->GetGhostInstances(), Blueprints, Frames));
		}
		if (Stats.Instances < Built + Frames * 2 + Blueprints + Items)
		{
			Fail(FString::Printf(TEXT("%s: only %lld instances for %d buildings, %d frames, %d blueprints and %d items"), Phase, Stats.Instances, Built, Frames, Blueprints, Items));
		}
	};
	const auto CountBuilt = [=, this]() -> int32
	{
		int32 Built = 0;
		// Only the room's: the start may have buildings of its own.
		const colony::CellPos R = State->Room;
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			const bool bInRoom = View.x >= R.x && View.y >= R.y && View.x < R.x + RoomW && View.y < R.y + RoomH;
			Built += bInRoom && View.category == colony::ThingCategory::Building && View.stage == colony::ConstructionStage::Built ? 1 : 0;
		}
		return Built;
	};

	// 1. A new sim: the items the crashed colonists brought are drawn, each stack as a pile.
	FPhase Items;
	Items.Name = TEXT("buildings_items");
	Items.WarmupSeconds = 4.0f;
	Items.MeasureSeconds = 2.0f;
	Items.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Drawn())
		{
			Fail(TEXT("USimSubsystem or UBuildingSubsystem did not start"));
			return;
		}
		BuildingsSmokeSetRoofs(0);
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(BuildingsSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		Listen();
		LookAt(Home(), 16.0, 30.0, 72.0);
	};
	Items.Verify = [=, this]()
	{
		CheckMatches(TEXT("buildings_items"));
		// A1: every def that names a mesh (visual.mesh) has it made; the PlaceholderArt commandlet makes them (assets/manifest.json).
		if (const colony::Sim* Core = SimOf())
		{
			int32 Named = 0;
			TArray<FString> Missing;
			const colony::DefDatabase& Defs = Core->defs();
			for (const colony::DefId Id : Defs.idsOfKind("Things"))
			{
				const std::string MeshPath = Defs.get(Id).text("visual.mesh");
				// An aircraft's visual.mesh names its art folder of parts (the aircraft smoke checks those), not one mesh.
				if (!MeshPath.empty() && !Defs.get(Id).has("aircraft"))
				{
					++Named;
					if (!StaticLoadObject(UStaticMesh::StaticClass(), nullptr, UTF8_TO_TCHAR(MeshPath.c_str())))
					{
						Missing.Add(UTF8_TO_TCHAR(Defs.get(Id).defName().c_str()));
					}
				}
			}
			Notes.Add(FString::Printf(TEXT("buildings_items: %d defs name a mesh, %d found"), Named, Named - Missing.Num()));
			// Moving parts (visual.moving): each part's mesh is made (codex-art) and the model's clips were read (codex-models).
			int32 MovingDefs = 0;
			int32 MovingMeshes = 0;
			TArray<FString> MovingMissing;
			for (const colony::DefId Id : Defs.idsOfKind("Things"))
			{
				const colony::Def& Def = Defs.get(Id);
				const size_t PartCount = Def.count("visual.moving.parts");
				if (PartCount == 0)
				{
					continue;
				}
				++MovingDefs;
				const FString SetName = UTF8_TO_TCHAR(Def.text("visual.moving.anims").c_str());
				if (!PropAnims::Find(SetName))
				{
					MovingMissing.Add(SetName + TEXT(" clips"));
				}
				for (size_t P = 0; P < PartCount; ++P)
				{
					const std::string PartMesh = Def.text(("visual.moving.parts." + std::to_string(P) + ".mesh").c_str());
					if (StaticLoadObject(UStaticMesh::StaticClass(), nullptr, UTF8_TO_TCHAR(PartMesh.c_str())))
					{
						++MovingMeshes;
					}
					else
					{
						MovingMissing.Add(UTF8_TO_TCHAR(PartMesh.c_str()));
					}
				}
			}
			Notes.Add(FString::Printf(TEXT("buildings_items: %d defs with moving parts, %d part meshes found"), MovingDefs, MovingMeshes));
			if (!MovingMissing.IsEmpty())
			{
				Fail(FString::Printf(TEXT("buildings_items: moving parts missing %s: run the codex-models and codex-art art steps"), *FString::Join(MovingMissing, TEXT(", "))));
			}
			if (!Missing.IsEmpty())
			{
				Fail(FString::Printf(TEXT("buildings_items: no mesh for %s: run python tools/placeholder_art.py, then the PlaceholderArt commandlet (assets/manifest.json)"), *FString::Join(Missing, TEXT(", "))));
			}
		}
		UBuildingSubsystem* Buildings = Drawn();
		if (Buildings && Buildings->IsBuilt())
		{
			const FBuildingStats& Stats = Buildings->GetStats();
			Notes.Add(FString::Printf(TEXT("buildings_items: %d items drawn as %lld instances in %d components, %d meshes, first build %lld chunk rebuilds, slowest %.2f ms"), Stats.Items, Stats.Instances,
				Stats.Components, Stats.Meshes, Stats.ChunkRebuilds, Stats.SlowestChunkMs));
			if (Stats.Items < 10)
			{
				Fail(FString::Printf(TEXT("buildings_items: only %d items drawn, the scenario drops far more"), Stats.Items));
			}
		}
	};
	Phases.Add(MoveTemp(Items));

	// 2. A stack of 75 steel is a pile of six, a single piece one.
	FPhase Stacks;
	Stacks.Name = TEXT("buildings_stacks");
	Stacks.WarmupSeconds = 1.0f;
	Stacks.MeasureSeconds = 2.0f;
	Stacks.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = SimOf();
		UBuildingSubsystem* Buildings = Drawn();
		if (!B || !Sim || !Buildings)
		{
			return;
		}
		// Two clear cells side by side, far from anything, so no other thing changes that chunk.
		colony::CellPos Spot;
		if (!BuildingsSmokeFindRect(Sim->map(), Home(), 4, 2, Spot))
		{
			Fail(TEXT("buildings_stacks: no clear ground near the colonists"));
			return;
		}
		State->StackCell[0] = colony::CellPos{Spot.x + 1, Spot.y, 0};
		State->StackCell[1] = colony::CellPos{Spot.x + 3, Spot.y, 0};
		State->bStackPlaced = true;
		B->SetSpeed(0);
		B->StepOnce();
		Buildings->Refresh();
		State->StackInstancesBefore = static_cast<int32>(Buildings->GetStats().Instances);
		B->Submit(colony::SpawnThingCommand{"Steel", State->StackCell[0], 1});
		B->Submit(colony::SpawnThingCommand{"Steel", State->StackCell[1], 75});
		B->StepOnce();
		Buildings->Refresh();
		LookAt(State->StackCell[0], 9.0, 20.0, 72.0, 0.0, 2.0f, 0.5f);
	};
	Stacks.Verify = [=, this]()
	{
		UBuildingSubsystem* Buildings = Drawn();
		if (!Buildings || !State->bStackPlaced)
		{
			return;
		}
		CheckMatches(TEXT("buildings_stacks"));
		const int32 Added = static_cast<int32>(Buildings->GetStats().Instances) - State->StackInstancesBefore;
		// The colonists are asleep, so nothing was picked up in the meantime: one piece plus a pile of six.
		if (Added != 7)
		{
			Fail(FString::Printf(TEXT("buildings_stacks: a single steel and a full stack of 75 added %d instances, wanted 1 + 6 = 7"), Added));
		}
		Notes.Add(FString::Printf(TEXT("buildings_stacks: a stack of 1 and a stack of 75 added %d instances"), Added));
	};
	Phases.Add(MoveTemp(Stacks));

	// 3. The plans: a room of walls with a door, a bed, a table and a stove, all as blueprints.
	FPhase Plans;
	Plans.Name = TEXT("buildings_blueprints");
	Plans.WarmupSeconds = 1.0f;
	Plans.MeasureSeconds = 2.0f;
	Plans.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = SimOf();
		if (!B || !Sim)
		{
			return;
		}
		if (!BuildingsSmokeFindRect(Sim->map(), Home(), RoomW + 2, RoomH + 2, State->Room, State->StackCell, 2))
		{
			Fail(TEXT("buildings_blueprints: no open level ground near the colonists for a room"));
			return;
		}
		// Keep the stack test's cells out of the way: the room starts a cell further out if it would cover them.
		State->bRoomFound = true;
		State->Room.x += 1;
		State->Room.y += 1;
		// Plan the room's ground flat first (docs/design/earthworks.md), so the bed, table and stove are not refused as too steep.
		{
			const colony::Map& Map = Sim->map();
			float Sum = 0.0f;
			int32 Corners = 0;
			for (int32 Y = 0; Y <= RoomH; ++Y)
			{
				for (int32 X = 0; X <= RoomW; ++X)
				{
					Sum += Map.groundHeight(State->Room.x + X, State->Room.y + Y);
					++Corners;
				}
			}
			B->Submit(colony::LevelEarthCommand{colony::CellRect{State->Room.x, State->Room.y, RoomW, RoomH, 0}, FMath::RoundToInt32(Sum / Corners * 100.0f)});
		}
		const auto Place = [&](const char* Def, const char* Stuff, int32 DX, int32 DY, colony::Rot4 Rot = colony::Rot4::North)
		{
			B->Submit(colony::PlaceBlueprintCommand{Def, Stuff, Cell(DX, DY), Rot});
			++State->Expected;
		};
		for (int32 X = 0; X < RoomW; ++X)
		{
			for (int32 Y = 0; Y < RoomH; ++Y)
			{
				const bool bEdge = X == 0 || Y == 0 || X == RoomW - 1 || Y == RoomH - 1;
				if (bEdge && !(X == 3 && Y == 0))
				{
					Place("Wall", "Steel", X, Y);
				}
			}
		}
		Place("Door", "Steel", 3, 0);
		Place("Bed", "WoodLog", 4, 1);
		Place("Table2x2", "WoodLog", 1, 1);
		Place("FueledStove", "", 2, 3, colony::Rot4::South); // faces into the room: work spot (3, 2), not the north wall
		B->SetSpeed(0);
		B->StepOnce();
		LookAt(Cell(RoomW / 2, RoomH / 2), 14.0, 60.0, 50.0, 0.0, 0.0f, 0.5f);
	};
	Plans.Verify = [=, this]()
	{
		UBuildingSubsystem* Buildings = Drawn();
		if (!Buildings || !State->bRoomFound)
		{
			return;
		}
		if (State->FailedCommands > 0)
		{
			Fail(FString::Printf(TEXT("buildings_blueprints: %d plans were refused (%s)"), State->FailedCommands, *State->FirstFailure));
		}
		CheckMatches(TEXT("buildings_blueprints"));
		if (Buildings->GetStats().Blueprints != State->Expected)
		{
			Fail(FString::Printf(TEXT("buildings_blueprints: %d blueprints drawn, %d placed"), Buildings->GetStats().Blueprints, State->Expected));
		}
		Notes.Add(FString::Printf(TEXT("buildings_blueprints: %d blueprints drawn as ghosts, %d meshes made"), Buildings->GetStats().Blueprints, Buildings->GetStats().Meshes));
	};
	Phases.Add(MoveTemp(Plans));

	// 4. The colonists carry materials and start building: frames rise inside their ghosts, finished walls stand.
	FPhase Frames;
	Frames.Name = TEXT("buildings_frames");
	Frames.WarmupSeconds = 1.0f;
	Frames.MeasureSeconds = 30.0f;
	Frames.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !State->bRoomFound)
		{
			return;
		}
		WorkAllDay();
		B->SetSpeed(3);
		LookAt(Cell(RoomW / 2, RoomH / 2), 14.0, 60.0, 50.0, 0.0, 0.0f, 0.5f);
	};
	Frames.OnFrame = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UBuildingSubsystem* Buildings = Drawn();
		if (!B || !Buildings || !State->bRoomFound)
		{
			return;
		}
		// Run on until the picture holds all three stages at once, then hold it for the screenshot.
		const FBuildingStats& Stats = Buildings->GetStats();
		const bool bAllStages = Stats.Frames >= 1 && Stats.Built >= 1 && Stats.Blueprints >= 1;
		if (bAllStages)
		{
			B->SetSpeed(0);
			return;
		}
		// As many steps a second on a slow PC as on a fast one (sim steps by the frame's length, at least the old 40).
		for (int32 I = 0, N = BuildingsSmokeSteps(GetWorld(), 40); I < N; ++I)
		{
			B->StepOnce();
		}
		Buildings->Refresh();
	};
	Frames.Verify = [=, this]()
	{
		UBuildingSubsystem* Buildings = Drawn();
		if (!Buildings || !State->bRoomFound)
		{
			return;
		}
		CheckMatches(TEXT("buildings_frames"));
		const FBuildingStats& Stats = Buildings->GetStats();
		if (Stats.Frames < 1 || Stats.Built < 1 || Stats.Blueprints < 1)
		{
			Fail(FString::Printf(TEXT("buildings_frames: after 30 s there were %d frames, %d built and %d blueprints, wanted some of each"), Stats.Frames, Stats.Built, Stats.Blueprints));
		}
		Notes.Add(FString::Printf(TEXT("buildings_frames: %d frames, %d built, %d blueprints at once, slowest chunk rebuild %.2f ms"), Stats.Frames, Stats.Built, Stats.Blueprints, Stats.SlowestChunkMs));
		Bridge()->SetSpeed(0);
	};
	Phases.Add(MoveTemp(Frames));

	// 5. Everything gets built.
	FPhase Done;
	Done.Name = TEXT("buildings_built");
	Done.WarmupSeconds = 1.0f;
	Done.MeasureSeconds = 60.0f;
	Done.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (B && State->bRoomFound)
		{
			B->SetSpeed(3);
		}
	};
	Done.OnFrame = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UBuildingSubsystem* Buildings = Drawn();
		if (!B || !Buildings || !State->bRoomFound)
		{
			return;
		}
		if (CountBuilt() >= State->Expected)
		{
			B->SetSpeed(0);
			return;
		}
		for (int32 I = 0, N = BuildingsSmokeSteps(GetWorld(), 60); I < N; ++I)
		{
			B->StepOnce();
		}
		Buildings->Refresh();
	};
	Done.Verify = [=, this]()
	{
		UBuildingSubsystem* Buildings = Drawn();
		if (!Buildings || !State->bRoomFound)
		{
			return;
		}
		const int32 Built = CountBuilt();
		if (Built < State->Expected)
		{
			Fail(FString::Printf(TEXT("buildings_built: only %d of %d buildings were finished in 60 s"), Built, State->Expected));
			return;
		}
		CheckMatches(TEXT("buildings_built"));
		const FBuildingStats& Stats = Buildings->GetStats();
		if (Stats.Frames != 0 || Stats.Blueprints != 0)
		{
			Fail(FString::Printf(TEXT("buildings_built: %d frames and %d blueprints are still drawn"), Stats.Frames, Stats.Blueprints));
		}
		if (Stats.Doors != 1)
		{
			Fail(FString::Printf(TEXT("buildings_built: %d doors drawn, wanted 1"), Stats.Doors));
		}
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Building && View.stage == colony::ConstructionStage::Built && View.def == SimOf()->defs().idOf("Things", "Door"))
			{
				State->Door = View.id;
			}
		}
		Notes.Add(FString::Printf(TEXT("buildings_built: %d buildings standing as %lld instances in %d components, %d meshes, slowest chunk rebuild %.2f ms"), Built, Stats.Instances, Stats.Components,
			Stats.Meshes, Stats.SlowestChunkMs));
		LookAt(Cell(RoomW / 2, RoomH / 2), 12.0, 60.0, 62.0, 0.0, 0.0f, 0.5f);
	};
	Phases.Add(MoveTemp(Done));

	// 6. The room from above with its roof off (the overseer view), then from the side with the roof on.
	FPhase Inside;
	Inside.Name = TEXT("buildings_inside");
	Inside.WarmupSeconds = 2.0f;
	Inside.MeasureSeconds = 2.0f;
	Inside.Setup = [=, this]()
	{
		if (State->bRoomFound)
		{
			BuildingsSmokeSetRoofs(0);
			LookAt(Cell(RoomW / 2, RoomH / 2), 11.0, 60.0, 62.0, 0.0, 0.0f, 0.5f);
		}
	};
	Phases.Add(MoveTemp(Inside));

	FPhase Roofed;
	Roofed.Name = TEXT("buildings_roofed");
	Roofed.WarmupSeconds = 2.0f;
	Roofed.MeasureSeconds = 2.0f;
	Roofed.Setup = [=, this]()
	{
		if (State->bRoomFound)
		{
			BuildingsSmokeSetRoofs(1);
			LookAt(Cell(RoomW / 2, 0), 17.0, 110.0, 38.0, 0.0, 0.0f, 0.5f);
		}
	};
	Roofed.Verify = [=, this]() { BuildingsSmokeSetRoofs(0); };
	Phases.Add(MoveTemp(Roofed));

	// 7. A stockpile is made inside the room and a colonist is ordered to haul the big steel stack to it: the door
	// opens as the colonist comes to it, the leaf slides into the wall, and it shuts when they are through.
	FPhase Door;
	Door.Name = TEXT("buildings_door");
	Door.WarmupSeconds = 0.5f;
	Door.MeasureSeconds = 25.0f;
	Door.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !State->bRoomFound || State->Door == colony::kNoEntity)
		{
			return;
		}
		// The colonist nearest the steel stack that is the player's own.
		colony::Entity Steel = colony::kNoEntity;
		const colony::DefId SteelDef = SimOf()->defs().idOf("Things", "Steel");
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Item && View.def == SteelDef && View.stackCount == 75 && Steel == colony::kNoEntity)
			{
				Steel = View.id;
			}
		}
		float Nearest = 1.0e9f;
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			if (View.category == colony::ThingCategory::Pawn && View.faction == 1 && !View.dead && !View.downed)
			{
				const float Distance = FVector2D::Distance(FVector2D(View.x, View.y), FVector2D(State->StackCell[1].x, State->StackCell[1].y));
				if (Distance < Nearest)
				{
					Nearest = Distance;
					State->Walker = View.id;
				}
			}
		}
		if (State->Walker == colony::kNoEntity || Steel == colony::kNoEntity)
		{
			Fail(TEXT("buildings_door: no colonist or no steel stack to haul"));
			return;
		}
		B->SetSpeed(0);
		B->Submit(colony::CreateStockpileCommand{colony::CellRect{State->Room.x + 3, State->Room.y + 1, 1, 2, 0}});
		B->StepOnce();
		B->Submit(colony::OrderHaulCommand{State->Walker, Steel});
		B->StepOnce();
		State->bDoorOrdered = true;
		LookAt(Cell(3, 0), 5.5, 90.0, 22.0, 1.0);
	};
	Door.OnFrame = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UBuildingSubsystem* Buildings = Drawn();
		if (!B || !Buildings || !State->bDoorOrdered || State->bArrived)
		{
			return;
		}
		// One sim step a frame (about 10x real time here): the door's opening is drawn between snapshots. On a slow PC's long
		// frame up to three, so the haul still fits the 25 s (at 5 fps one a frame gave it only ~125 steps).
		for (int32 I = 0, N = FMath::Clamp(FMath::RoundToInt(GetWorld()->GetDeltaSeconds() * 30.0f), 1, 3); I < N; ++I)
		{
			B->StepOnce();
		}
		const float Shown = Buildings->GetDoorShown(State->Door);
		if (PhaseTime > 0.0f && FMath::FloorToInt32(PhaseTime * 2.0f) != State->DoorLog.Num())
		{
			const colony::ThingView* Walker = B->GetCurrentSnapshot().find(State->Walker);
			const colony::ThingView* Door = B->GetCurrentSnapshot().find(State->Door);
			State->DoorLog.Add(FString::Printf(TEXT("t=%.1f walker (%.1f, %.1f) job %d door raw %.2f shown %.2f"), PhaseTime, Walker ? Walker->x : -1.0f, Walker ? Walker->y : -1.0f,
				Walker ? static_cast<int32>(Walker->job) : -1, Door ? Door->doorOpen : -1.0f, Shown));
		}
		State->MaxDoorShown = FMath::Max(State->MaxDoorShown, Shown);
		State->MaxLeafCm = FMath::Max(State->MaxLeafCm, Buildings->GetDoorLeafOffsetCm(State->Door));
		// Opened wide and shut again: done.
		State->bDoorOpened = State->bDoorOpened || State->MaxDoorShown >= 0.95f;
		if (State->bDoorOpened && Shown >= 0.0f && Shown < 0.02f)
		{
			State->bArrived = true;
		}
	};
	Door.Verify = [=, this]()
	{
		UBuildingSubsystem* Buildings = Drawn();
		if (!Buildings || !State->bDoorOrdered)
		{
			return;
		}
		const float Now = Buildings->GetDoorShown(State->Door);
		if (!State->bArrived)
		{
			for (const FString& Line : State->DoorLog)
			{
				Notes.Add(Line);
			}
			Fail(FString::Printf(TEXT("buildings_door: in 25 s the door was drawn open at most %.2f (leaf %.0f cm) and %.2f at the end; it should open fully and shut again"), State->MaxDoorShown, State->MaxLeafCm, Now));
		}
		else if (State->MaxLeafCm < 50.0f)
		{
			Fail(FString::Printf(TEXT("buildings_door: the door leaf moved only %.0f cm while it opened"), State->MaxLeafCm));
		}
		Notes.Add(FString::Printf(TEXT("buildings_door: drawn open up to %.2f (leaf moved up to %.0f cm), shut again: %d"), State->MaxDoorShown, State->MaxLeafCm, State->bArrived));
	};
	Phases.Add(MoveTemp(Door));

	// 7b. Destruction (docs/design/destruction.md): one of the room's walls is battered half down and shows cracks, the
	// next is wrecked outright and falls apart into pieces of steel and dust, which settle as its rubble.
	FPhase Wreck;
	Wreck.Name = TEXT("buildings_wreck");
	Wreck.WarmupSeconds = 1.0f;
	Wreck.MeasureSeconds = 8.0f;
	Wreck.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = SimOf();
		if (!B || !Sim || !State->bRoomFound)
		{
			return;
		}
		// The room's west wall, away from the door.
		colony::Entity Cracked = colony::kNoEntity;
		colony::Entity Broken = colony::kNoEntity;
		for (int32 DY = 1; DY < RoomH - 1 && Broken == colony::kNoEntity; ++DY)
		{
			const colony::Entity Here = Sim->map().buildingAt(Cell(0, DY));
			if (Here == colony::kNoEntity || Here == State->Door)
			{
				continue;
			}
			if (Cracked == colony::kNoEntity)
			{
				Cracked = Here;
				State->WreckCell = Cell(0, DY);
			}
			else
			{
				Broken = Here;
			}
		}
		if (Cracked == colony::kNoEntity || Broken == colony::kNoEntity)
		{
			Fail(TEXT("buildings_wreck: found no two walls on the room's west side"));
			return;
		}
		const colony::ThingView* CrackedView = B->GetCurrentSnapshot().find(Cracked);
		Sim->combat().damageBuilding(Cracked, CrackedView && CrackedView->maxHitPoints > 0 ? CrackedView->maxHitPoints * 6 / 10 : 100);
		Sim->combat().damageBuilding(Broken, 1000000);
		B->StepOnce();
		B->StepOnce();
		LookAt(State->WreckCell, 7.0, 0.0, 25.0, 1.0);
	};
	Wreck.Verify = [=, this]()
	{
		const UWreckSubsystem* Wrecks = GetWorld()->GetSubsystem<UWreckSubsystem>();
		const colony::Sim* Sim = SimOf();
		if (!Wrecks || !Sim || !State->bRoomFound)
		{
			return;
		}
		int32 Rubble = 0;
		const int32 RubbleKind = Sim->filth().kindIndex("Rubble");
		for (int32 DY = 0; DY < RoomH; ++DY)
		{
			for (const colony::FilthPile& Pile : Sim->filth().at(Cell(0, DY)))
			{
				Rubble += static_cast<int32>(Pile.kind) == RubbleKind ? Pile.thickness : 0;
			}
		}
		Notes.Add(FString::Printf(TEXT("buildings_wreck: %d wrecks drawn, %d pieces settled, %d lying now; %d rubble layers on the west wall"),
			Wrecks->GetWrecksMade(), Wrecks->GetPiecesSettled(), Wrecks->GetPiecesAlive(), Rubble));
		if (Wrecks->GetWrecksMade() < 1 || Wrecks->GetPiecesSettled() < 4)
		{
			Fail(FString::Printf(TEXT("buildings_wreck: the wrecked wall made %d wrecks with %d settled pieces"), Wrecks->GetWrecksMade(), Wrecks->GetPiecesSettled()));
		}
		if (Rubble < 1)
		{
			Fail(TEXT("buildings_wreck: the sim left no rubble where the wall stood"));
		}
	};
	Phases.Add(MoveTemp(Wreck));

	// 7b. The Neon models with moving parts stand south of the room (spawned built): the parts are drawn and move; two
	// pictures a second and a half apart show the dish, lever, fans and egg in different poses.
	FPhase Moving;
	Moving.Name = TEXT("buildings_moving");
	Moving.WarmupSeconds = 2.0f;
	Moving.MeasureSeconds = 1.0f;
	Moving.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UBuildingSubsystem* Buildings = Drawn();
		if (!B || !Buildings || !State->bRoomFound)
		{
			return;
		}
		const auto SpawnBuilt = [&](const char* Def, int32 DX)
		{
			B->Submit(colony::SpawnThingCommand{Def, Cell(DX, RoomH + 3), 1});
		};
		SpawnBuilt("ShipSensorCluster", 0);
		SpawnBuilt("ShipComputerCore", 3);
		SpawnBuilt("PowerSwitch", 6);
		SpawnBuilt("Hatchery", 8);
		B->StepOnce();
		Buildings->Refresh();
		LookAt(Cell(5, RoomH + 3), 10.0, 160.0, 32.0, 0.0, 0.0f, 0.5f);
	};
	Moving.Verify = [=, this]()
	{
		UBuildingSubsystem* Buildings = Drawn();
		if (!Buildings || !State->bRoomFound)
		{
			return;
		}
		Notes.Add(FString::Printf(TEXT("buildings_moving: %d moving parts drawn, %d moved by a clip this frame"), Buildings->GetMovingParts(), Buildings->GetMovingPartsAnimated()));
		if (Buildings->GetMovingParts() > 0 && Buildings->GetMovingPartsAnimated() == 0)
		{
			Fail(TEXT("buildings_moving: moving parts are drawn but no clip moves them (PropAnims files from the codex-models step?)"));
		}
	};
	Phases.Add(MoveTemp(Moving));

	FPhase MovingLater;
	MovingLater.Name = TEXT("buildings_moving_later");
	MovingLater.WarmupSeconds = 1.5f;
	MovingLater.MeasureSeconds = 1.0f;
	MovingLater.Setup = []() {};
	Phases.Add(MoveTemp(MovingLater));

	// 7c. Knock-overs (docs/design/solids.md): a chair and a standing lamp south of the room are knocked over; the sim has
	// them lying, their models fall and lie still, their measured shapes are their physics collision, and stood up again
	// they are drawn standing.
	FPhase Topple;
	Topple.Name = TEXT("buildings_topple");
	Topple.WarmupSeconds = 0.3f;
	Topple.MeasureSeconds = 2.5f;
	Topple.ScreenshotAt = 2.0f;
	const TSharedRef<TArray<colony::Entity>> Toppled = MakeShared<TArray<colony::Entity>>();
	const TSharedRef<int32> FallingAtStart = MakeShared<int32>(0);
	Topple.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UBuildingSubsystem* Buildings = Drawn();
		colony::Sim* Sim = SimOf();
		if (!B || !Buildings || !Sim || !State->bRoomFound)
		{
			return;
		}
		const char* Defs[] = {"DiningChair", "StandingLamp"};
		for (int32 I = 0; I < 2; ++I)
		{
			const colony::Entity Thing = Sim->things().spawn(Defs[I], Cell(12 + 3 * I, RoomH + 3), 1, colony::Rot4::North);
			if (Thing == colony::kNoEntity)
			{
				Fail(FString::Printf(TEXT("buildings_topple: no %s spawned"), UTF8_TO_TCHAR(Defs[I])));
				continue;
			}
			Toppled->Add(Thing);
		}
		B->StepOnce();
		for (const colony::Entity Thing : *Toppled)
		{
			if (!Sim->topple().push(Thing, 1.0f, 0.0f, 1.0e6f, static_cast<uint64_t>(B->GetCurrentSnapshot().steps), 5.0f))
			{
				Fail(TEXT("buildings_topple: a pushed chair or lamp didn't fall"));
			}
		}
		B->StepOnce();
		Buildings->Refresh();
		*FallingAtStart = Buildings->GetFalling();
		LookAt(Cell(13, RoomH + 3), 6.0, 160.0, 30.0, 0.0, 0.5f, 0.5f);
		B->SetSpeed(1);
	};
	Topple.Verify = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UBuildingSubsystem* Buildings = Drawn();
		colony::Sim* Sim = SimOf();
		if (!B || !Buildings || !Sim || !State->bRoomFound)
		{
			return;
		}
		B->SetSpeed(0);
		int32 Down = 0;
		int32 Solid = 0;
		for (const colony::Entity Thing : *Toppled)
		{
			const colony::ThingView* View = B->GetCurrentSnapshot().find(Thing);
			Down += View && View->toppled ? 1 : 0;
			// Its model's physics collision: the measured pieces (the solid-shapes art step).
			if (View)
			{
				const std::string Path = Sim->defs().get(View->def).text("visual.mesh");
				const UStaticMesh* Mesh = Path.empty() ? nullptr : LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Path.c_str()));
				Solid += Mesh && Mesh->GetBodySetup() && Mesh->GetBodySetup()->AggGeom.ConvexElems.Num() > 0 ? 1 : 0;
			}
		}
		Notes.Add(FString::Printf(TEXT("buildings_topple: %d of %d down in the sim, %d falling when drawn, %d still falling after 2.5 s, %d with measured collision"),
			Down, Toppled->Num(), *FallingAtStart, Buildings->GetFalling(), Solid));
		if (Down != Toppled->Num())
		{
			Fail(TEXT("buildings_topple: the snapshot doesn't have them knocked over"));
		}
		if (*FallingAtStart < 1)
		{
			Fail(TEXT("buildings_topple: nothing was drawn falling"));
		}
		if (Buildings->GetFalling() != 0)
		{
			Fail(TEXT("buildings_topple: a fall never ended"));
		}
		if (Solid != Toppled->Num())
		{
			Fail(TEXT("buildings_topple: a model has no measured collision (solid-shapes art step)"));
		}
		for (const colony::Entity Thing : *Toppled)
		{
			Sim->topple().upright(Thing);
		}
		B->StepOnce();
		Buildings->Refresh();
		for (const colony::Entity Thing : *Toppled)
		{
			const colony::ThingView* View = B->GetCurrentSnapshot().find(Thing);
			if (View && View->toppled)
			{
				Fail(TEXT("buildings_topple: stood up, it is still down"));
			}
		}
	};
	Phases.Add(MoveTemp(Topple));

	// 7d. Batch 22 (docs/design/codex-models.md "Batch 22"): wall-mounted decor hung on the room's north and east walls
	// from inside, the rugs, couch and ceiling lights in the open, and the skyhull and orbital parts in a row (the Neon lift
	// engine and large thruster move). Spawned built; each model is checked to be drawn as its own mesh.
	const auto Batch22Phase = [=, this](const TCHAR* Name, TArray<TPair<FString, TPair<FIntPoint, colony::Rot4>>> Things, FIntPoint LookCell, double Distance, double Yaw, double Pitch)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.WarmupSeconds = 3.0f;
		Phase.MeasureSeconds = 1.0f;
		Phase.Setup = [=, this]()
		{
			USimSubsystem* B = Bridge();
			UBuildingSubsystem* Buildings = Drawn();
			if (!B || !Buildings || !State->bRoomFound)
			{
				return;
			}
			for (const TPair<FString, TPair<FIntPoint, colony::Rot4>>& Thing : Things)
			{
				colony::SpawnThingCommand Spawn{TCHAR_TO_UTF8(*Thing.Key), Cell(Thing.Value.Key.X, Thing.Value.Key.Y), 1};
				Spawn.rot = Thing.Value.Value;
				B->Submit(Spawn);
			}
			B->StepOnce();
			Buildings->Refresh();
			LookAt(Cell(LookCell.X, LookCell.Y), Distance, Yaw, Pitch, 0.0, 0.0f, 0.5f);
		};
		Phase.Verify = [=, this]()
		{
			const colony::Sim* Sim = SimOf();
			if (!Sim)
			{
				return;
			}
			TArray<FString> Missing;
			for (const TPair<FString, TPair<FIntPoint, colony::Rot4>>& Thing : Things)
			{
				const std::string Path = Sim->defs().get(Sim->defs().idOf("Things", TCHAR_TO_UTF8(*Thing.Key))).text("visual.mesh");
				if (Path.empty() || !LoadObject<UStaticMesh>(nullptr, UTF8_TO_TCHAR(Path.c_str())))
				{
					Missing.Add(Thing.Key);
				}
			}
			Notes.Add(FString::Printf(TEXT("%s: %d things, models missing: %s"), Name, Things.Num(), Missing.Num() ? *FString::Join(Missing, TEXT(", ")) : TEXT("none")));
			if (Missing.Num() > 0)
			{
				Fail(FString::Printf(TEXT("%s: no model for %s"), Name, *FString::Join(Missing, TEXT(", "))));
			}
		};
		return Phase;
	};
	using FB22 = TPair<FString, TPair<FIntPoint, colony::Rot4>>;
	const auto B22 = [](const TCHAR* Def, int32 X, int32 Y, colony::Rot4 Rot = colony::Rot4::North) { return FB22(Def, TPair<FIntPoint, colony::Rot4>(FIntPoint(X, Y), Rot)); };
	Phases.Add(Batch22Phase(TEXT("buildings_b22_walls"),
		{B22(TEXT("PaintingFancyA"), 1, RoomH - 2, colony::Rot4::South), B22(TEXT("WallLamp"), 2, RoomH - 2, colony::Rot4::South),
		 B22(TEXT("PaintingFancyB"), 3, RoomH - 2, colony::Rot4::South), B22(TEXT("Curtains"), 4, RoomH - 2, colony::Rot4::South),
		 B22(TEXT("WallMirror"), RoomW - 2, 1, colony::Rot4::West), B22(TEXT("WallTorchLamp"), RoomW - 2, 2, colony::Rot4::West)},
		FIntPoint(RoomW / 2, RoomH / 2), 7.0, 250.0, 25.0));
	Phases.Add(Batch22Phase(TEXT("buildings_b22_decor"),
		{B22(TEXT("RugWoven"), 0, RoomH + 7), B22(TEXT("RugRound"), 3, RoomH + 7), B22(TEXT("RugRunner"), 6, RoomH + 7), B22(TEXT("RugLarge"), 8, RoomH + 7),
		 B22(TEXT("Couch"), 0, RoomH + 11), B22(TEXT("Ottoman"), 3, RoomH + 11), B22(TEXT("GrandfatherClock"), 5, RoomH + 11),
		 B22(TEXT("Chandelier"), 7, RoomH + 11), B22(TEXT("CeilingLamp"), 9, RoomH + 11), B22(TEXT("PaintingHangingC"), 11, RoomH + 11),
		 B22(TEXT("WallClock"), 12, RoomH + 11), B22(TEXT("OxygenPump"), 13, RoomH + 11)},
		FIntPoint(6, RoomH + 9), 13.0, 200.0, 40.0));
	Phases.Add(Batch22Phase(TEXT("buildings_b22_skyhull"),
		{B22(TEXT("LiftEngine"), 0, RoomH + 15), B22(TEXT("ThrusterLarge"), 4, RoomH + 15), B22(TEXT("PilotConsole"), 7, RoomH + 15),
		 B22(TEXT("ChemfuelTankSmall"), 10, RoomH + 15), B22(TEXT("ChemfuelTankLarge"), 13, RoomH + 15), B22(TEXT("ThrusterSmall"), 17, RoomH + 15),
		 B22(TEXT("VacBarrier"), 19, RoomH + 15), B22(TEXT("LiftFieldExtender"), 21, RoomH + 15), B22(TEXT("SignalJammer"), 0, RoomH + 20),
		 B22(TEXT("LiftAnchor"), 3, RoomH + 20), B22(TEXT("OrbitalScanner"), 8, RoomH + 20), B22(TEXT("LiftPanel"), 11, RoomH + 20),
		 B22(TEXT("LiftCore"), 12, RoomH + 20), B22(TEXT("BlocksVoidstone"), 13, RoomH + 20), B22(TEXT("ChunkVoidstone"), 14, RoomH + 20)},
		FIntPoint(9, RoomH + 18), 20.0, 200.0, 35.0));
	Phases.Add(Batch22Phase(TEXT("buildings_b22_engine"), {}, FIntPoint(1, RoomH + 16), 7.0, 220.0, 25.0));

	// 8. A new sim wipes the picture.
	FPhase Fresh;
	Fresh.Name = TEXT("buildings_new_sim");
	Fresh.WarmupSeconds = 3.0f;
	Fresh.MeasureSeconds = 1.0f;
	Fresh.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B)
		{
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 7;
		Options.MapSize = 256;
		B->SetWorldOrigin(BuildingsSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("buildings_new_sim: the game's data did not load"));
			return;
		}
		B->SetSpeed(0);
	};
	Fresh.Verify = [=, this]()
	{
		UBuildingSubsystem* Buildings = Drawn();
		if (!Buildings)
		{
			return;
		}
		CheckMatches(TEXT("buildings_new_sim"));
		// The new map may have buildings of its own (seed 7 has 17 ancient walls): what is drawn must be those, and no plans.
		int32 Fresh = 0;
		for (const colony::ThingView& View : Bridge()->GetCurrentSnapshot().things)
		{
			Fresh += View.category == colony::ThingCategory::Building && View.stage == colony::ConstructionStage::Built ? 1 : 0;
		}
		if (Buildings->IsBuilt() && (Buildings->GetStats().Built != Fresh || Buildings->GetStats().Blueprints != 0))
		{
			Fail(FString::Printf(TEXT("buildings_new_sim: %d buildings and %d blueprints are drawn after a new start, which has %d buildings and no plans"),
				Buildings->GetStats().Built, Buildings->GetStats().Blueprints, Fresh));
		}
	};
	Phases.Add(MoveTemp(Fresh));
}
