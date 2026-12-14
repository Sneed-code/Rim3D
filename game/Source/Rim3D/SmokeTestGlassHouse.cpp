// Smoke test `glasshouse` (docs/design/glass-houses.md): a 9 x 7 glass house with a double door and an irrigation unit on a
// flat map, drawn by UGlassHouseSubsystem: the gable roof, the arch and the dome, the inside, a pane broken by a small
// blast (shards flying), and three walls being built (frame going up, frame done, glazing half done) beside a plan.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"

#include "BuildingSubsystem.h"
#include "GlassHouseSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/GlassHouses.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector GlassSmokeOrigin(-900000.0, 0.0, 0.0);
	constexpr int32 GlassSmokeW = 9;
	constexpr int32 GlassSmokeH = 7;

	struct FGlassSmokeState
	{
		colony::CellPos Corner{0, 0, 0};   // the ring's south-west wall
		colony::Entity Wall = colony::kNoEntity;  // a west wall the roof shape is chosen on
		int32 MaxShards = 0;
	};
}

void USmokeTestSubsystem::BuildGlassHousePhases()
{
	const TSharedRef<FGlassSmokeState> State = MakeShared<FGlassSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Drawn = [this]() { return GetWorld()->GetSubsystem<UGlassHouseSubsystem>(); };
	const auto SimOf = [=]() -> colony::Sim* { USimSubsystem* B = Bridge(); return B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr; };
	const auto LookAt = [=, this](double CX, double CY, double Metres, double HeadingDegrees, double PitchDegrees, double RaiseMetres)
	{
		const FVector Target = Bridge()->SimToWorld(static_cast<float>(CX), static_cast<float>(CY), 0) + FVector(0.0, 0.0, RaiseMetres * 100.0);
		const FRotator Look(-PitchDegrees, HeadingDegrees, 0.0);
		ViewFrom(Target - Look.Vector() * Metres * 100.0, Look);
	};
	const auto MidX = [State]() { return State->Corner.x + GlassSmokeW * 0.5; };
	const auto MidY = [State]() { return State->Corner.y + GlassSmokeH * 0.5; };
	const auto Steps = [=](int32 Count)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			Bridge()->StepOnce();
		}
	};
	const auto House = [=]() -> const colony::GlassHouse*
	{
		const colony::Sim* Sim = SimOf();
		return Sim ? Sim->glassHouses().houseAt(colony::CellPos{State->Corner.x + 2, State->Corner.y + 2, 0}) : nullptr;
	};
	const auto Shape = [=, this](colony::ThingMark Mark, colony::GlassRoofStyle Want, const TCHAR* Phase)
	{
		Bridge()->Submit(colony::ThingMarkCommand{State->Wall, Mark, true});
		Steps(2);
		const colony::GlassHouse* H = House();
		if (!H || H->style != Want)
		{
			Fail(FString::Printf(TEXT("%s: the roof shape did not change"), Phase));
		}
	};
	const auto CheckDrawn = [=, this](const TCHAR* Phase)
	{
		UGlassHouseSubsystem* G = Drawn();
		if (!G)
		{
			Fail(FString::Printf(TEXT("%s: UGlassHouseSubsystem did not start"), Phase));
			return;
		}
		const int32 Walls = 2 * (GlassSmokeW + GlassSmokeH) - 4 - 2;  // the ring less the double door's two cells
		if (G->GetWallsDrawn() < Walls)
		{
			Fail(FString::Printf(TEXT("%s: %d glass walls drawn, expected at least %d"), Phase, G->GetWallsDrawn(), Walls));
		}
		if (G->GetRoofsDrawn() < 1)
		{
			Fail(FString::Printf(TEXT("%s: no glass roof drawn"), Phase));
		}
	};

	// 1. A flat map; the ring of glass walls, the double door, the irrigation unit, potatoes inside.
	FPhase Setup;
	Setup.Name = TEXT("glasshouse_setup");
	Setup.WarmupSeconds = 2.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Drawn())
		{
			Fail(TEXT("USimSubsystem or UGlassHouseSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(GlassSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(10.0f, ECVF_SetByCode);
		}
		colony::Sim* Sim = SimOf();
		const colony::CellPos Home = Sim->stockpileCell() ? *Sim->stockpileCell() : colony::CellPos{128, 128, 0};
		State->Corner = colony::CellPos{Home.x + 12, Home.y + 4, 0};
		const int32 X0 = State->Corner.x;
		const int32 Y0 = State->Corner.y;
		for (int32 Y = Y0 - 3; Y <= Y0 + GlassSmokeH + 3; ++Y)
		{
			for (int32 X = X0 - 3; X <= X0 + GlassSmokeW + 5; ++X)
			{
				const colony::CellPos C{X, Y, 0};
				if (Sim->map().inBounds(C) && Sim->plants().has(C))
				{
					Sim->plants().remove(C);
				}
			}
		}
		const int32 DoorX = X0 + GlassSmokeW / 2 - 1;
		const auto Spawn = [B](const char* Def, colony::CellPos Cell, colony::Rot4 Rot)
		{
			colony::SpawnThingCommand Command;
			Command.def = Def;
			Command.cell = Cell;
			Command.rot = Rot;
			Command.count = 1;
			B->Submit(Command);
		};
		for (int32 Y = Y0; Y < Y0 + GlassSmokeH; ++Y)
		{
			for (int32 X = X0; X < X0 + GlassSmokeW; ++X)
			{
				const bool bEdge = X == X0 || Y == Y0 || X == X0 + GlassSmokeW - 1 || Y == Y0 + GlassSmokeH - 1;
				if (!bEdge || (Y == Y0 && (X == DoorX || X == DoorX + 1)))
				{
					continue;
				}
				Spawn("GlassWall", colony::CellPos{X, Y, 0}, colony::Rot4::North);
			}
		}
		Spawn("GlassDoubleDoor", colony::CellPos{DoorX, Y0, 0}, colony::Rot4::North);
		Spawn("Irrigator", colony::CellPos{X0 + GlassSmokeW + 1, Y0 + 2, 0}, colony::Rot4::East);
		Steps(3);
		const colony::DefId Potato = Sim->defs().idOf("Things", "Plant_Potato");
		for (int32 Y = Y0 + 2; Y < Y0 + GlassSmokeH - 1; ++Y)
		{
			for (int32 X = X0 + 1; X < X0 + GlassSmokeW - 1; ++X)
			{
				if (Potato.valid())
				{
					Sim->plants().place(colony::CellPos{X, Y, 0}, Potato, 0.35f + 0.08f * ((X + Y) % 5));
				}
			}
		}
		State->Wall = Sim->map().buildingAt(colony::CellPos{X0, Y0 + 3, 0});
		Steps(40);  // the room is roofed and found as a glass house
		LookAt(MidX(), MidY(), 18.0, 35.0, 25.0, 1.5);
	};
	Setup.Verify = [=, this]()
	{
		const colony::GlassHouse* H = House();
		if (!H)
		{
			Fail(TEXT("glasshouse_setup: the ring is not a glass house"));
			return;
		}
		Notes.Add(FString::Printf(TEXT("glasshouse_setup: %d floor cells, %d of %d walls glass, sealed %d, roof rise %.2f m"), H->cells,
			H->glazedWalls, H->walls, H->sealed ? 1 : 0, H->riseM));
		if (!H->sealed)
		{
			Fail(FString::Printf(TEXT("glasshouse_setup: not sealed (%d broken panes, %d floor cells unroofed)"), H->brokenPanes, H->openRoof));
		}
	};
	Phases.Add(MoveTemp(Setup));

	// 2. The gable roof from outside, a little above.
	FPhase Gable;
	Gable.Name = TEXT("glasshouse_gable");
	Gable.WarmupSeconds = 2.5f;
	Gable.MeasureSeconds = 1.5f;
	Gable.Setup = [=]() { LookAt(MidX(), MidY(), 17.0, 35.0, 22.0, 1.5); };
	Gable.Verify = [=]() { CheckDrawn(TEXT("glasshouse_gable")); };
	Phases.Add(MoveTemp(Gable));

	// 3. An arched roof.
	FPhase Arch;
	Arch.Name = TEXT("glasshouse_arch");
	Arch.WarmupSeconds = 2.5f;
	Arch.MeasureSeconds = 1.5f;
	Arch.Setup = [=]()
	{
		Shape(colony::ThingMark::GlassRoofArch, colony::GlassRoofStyle::Arch, TEXT("glasshouse_arch"));
		LookAt(MidX(), MidY(), 17.0, 300.0, 18.0, 1.5);
	};
	Arch.Verify = [=]() { CheckDrawn(TEXT("glasshouse_arch")); };
	Phases.Add(MoveTemp(Arch));

	// 4. A dome.
	FPhase Dome;
	Dome.Name = TEXT("glasshouse_dome");
	Dome.WarmupSeconds = 2.5f;
	Dome.MeasureSeconds = 1.5f;
	Dome.Setup = [=]()
	{
		Shape(colony::ThingMark::GlassRoofDome, colony::GlassRoofStyle::Dome, TEXT("glasshouse_dome"));
		LookAt(MidX(), MidY(), 17.0, 210.0, 24.0, 1.5);
	};
	Dome.Verify = [=]() { CheckDrawn(TEXT("glasshouse_dome")); };
	Phases.Add(MoveTemp(Dome));

	// 5. Inside, looking along the crops and up into the dome.
	FPhase Inside;
	Inside.Name = TEXT("glasshouse_inside");
	Inside.WarmupSeconds = 2.0f;
	Inside.MeasureSeconds = 1.5f;
	Inside.Setup = [=]() { LookAt(MidX() + 1.5, MidY(), 3.0, 180.0, -12.0, 1.7); };
	Phases.Add(MoveTemp(Inside));

	// 6. Back to the gable, and a small blast just outside the west wall breaks panes: shards fly.
	FPhase Break;
	Break.Name = TEXT("glasshouse_break");
	Break.WarmupSeconds = 1.0f;
	Break.MeasureSeconds = 3.0f;
	Break.ScreenshotAt = 0.25f;
	Break.Setup = [=, this]()
	{
		Shape(colony::ThingMark::GlassRoofGable, colony::GlassRoofStyle::Gable, TEXT("glasshouse_break"));
		LookAt(State->Corner.x - 0.5, MidY(), 9.0, 0.0, 12.0, 1.4);
		colony::ExplodeCommand Blast;
		Blast.x = State->Corner.x - 1.2f;
		Blast.y = static_cast<float>(MidY());
		Blast.radius = 1.6f;
		Blast.damage = 8.0f;
		Bridge()->Submit(Blast);
		Bridge()->SetSpeed(1);
	};
	Break.OnFrame = [=]()
	{
		if (UGlassHouseSubsystem* G = Drawn())
		{
			State->MaxShards = FMath::Max(State->MaxShards, G->GetShardsLive());
		}
	};
	Break.Verify = [=, this]()
	{
		Bridge()->SetSpeed(0);
		const colony::GlassHouse* H = House();
		PhaseNumbers.Add(TEXT("shards"), static_cast<float>(State->MaxShards));
		Notes.Add(FString::Printf(TEXT("glasshouse_break: %d broken panes, up to %d shards flying"), H ? H->brokenPanes : -1, State->MaxShards));
		if (!H || H->brokenPanes < 1)
		{
			Fail(TEXT("glasshouse_break: the blast broke no pane"));
		}
		else if (State->MaxShards < 1)
		{
			Fail(TEXT("glasshouse_break: panes broke but no shards flew"));
		}
	};
	Phases.Add(MoveTemp(Break));

	// 7. The shards lying, from a little further.
	FPhase Lying;
	Lying.Name = TEXT("glasshouse_shards");
	Lying.WarmupSeconds = 1.0f;
	Lying.MeasureSeconds = 1.0f;
	Lying.Setup = [=]() { LookAt(State->Corner.x - 1.0, MidY(), 6.0, 20.0, 40.0, 0.0); };
	Phases.Add(MoveTemp(Lying));

	// 8. Building stages: a plan, a frame going up, a frame done, the glazing half done.
	FPhase Stages;
	Stages.Name = TEXT("glasshouse_stages");
	Stages.WarmupSeconds = 2.0f;
	Stages.MeasureSeconds = 1.5f;
	Stages.Setup = [=, this]()
	{
		colony::Sim* Sim = SimOf();
		colony::Construction& Construction = Sim->construction();
		const colony::DefDatabase& Defs = Sim->defs();
		const colony::DefId Wall = Defs.idOf("Things", "GlassWall");
		const int32 Y = State->Corner.y - 4;
		const float Done[4] = {-1.0f, 0.3f, 0.55f, 0.78f};
		for (int32 K = 0; K < 4; ++K)
		{
			for (int32 X = 0; X < 2; ++X)
			{
				std::string Error;
				const colony::Entity Site = Construction.placeBlueprint(Wall, colony::DefId{}, colony::CellPos{State->Corner.x + K * 2 + X, Y, 0}, colony::Rot4::North, Error);
				if (Site == colony::kNoEntity || Done[K] < 0.0f)
				{
					continue;
				}
				Construction.deliver(Site, Defs.idOf("Things", "Steel"), 5);
				if (Done[K] > 0.55f)
				{
					Construction.deliver(Site, Defs.idOf("Things", "Glass"), 15);
				}
				if (colony::ConstructionSite* S = Sim->things().registry().try_get<colony::ConstructionSite>(Site))
				{
					S->workDone = S->workTotal * Done[K];
				}
			}
		}
		Steps(2);
		LookAt(State->Corner.x + 4.0, Y + 0.5, 8.0, 80.0, 18.0, 1.2);
	};
	Phases.Add(MoveTemp(Stages));
}
