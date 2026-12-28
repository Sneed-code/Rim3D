// Smoke test `wires` (docs/design/power-wires.md): a line from a generator over a post, two utility poles and a pylon to a
// wall, planned with the tool's own clicks; then in a storm, being strung by a builder, and torn with a live end.
#include "SmokeTest.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include "BuildingSubsystem.h"
#include "OrdersSubsystem.h"
#include "SimSubsystem.h"
#include "WireSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Wires.h"

#include <vector>

namespace
{
	const FVector WiresSmokeOrigin(500.0, -300.0, 200.0);

	struct FWiresSmokeState
	{
		colony::CellPos Home{128, 128, 0};
		TArray<colony::CellPos> Line;   // what the wire runs over, in order
		int32 ClicksRefused = 0;
		bool bClimbed = false;
		bool bCarried = false;
		float HighestM = 0.0f;
	};

	void WiresSmokeVar(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}
}

void USmokeTestSubsystem::BuildWiresPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FWiresSmokeState> State = MakeShared<FWiresSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Wires = [this]() { return GetWorld()->GetSubsystem<UWireSubsystem>(); };
	const auto Orders = [this]() { return GetWorld()->GetSubsystem<UOrdersSubsystem>(); };
	// The eye `Metres` from a cell, `RaiseM` over its ground, looking at a point `AtM` over it.
	const auto LookAt = [=, this](colony::CellPos Cell, double Metres, double HeadingDegrees, double RaiseM, double AtM)
	{
		const FVector Foot = Bridge()->SimToWorld(static_cast<float>(Cell.x) + 0.5f, static_cast<float>(Cell.y) + 0.5f, 0);
		const FVector Eye = Foot - FRotator(0.0, HeadingDegrees, 0.0).Vector() * Metres * 100.0 + FVector(0.0, 0.0, RaiseM * 100.0);
		ViewFrom(Eye, (Foot + FVector(0.0, 0.0, AtM * 100.0) - Eye).Rotation());
	};

	FPhase Setup;
	Setup.Name = TEXT("wires_place");
	Setup.WarmupSeconds = 1.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* const B = Bridge();
		if (!B || !Wires() || !Orders())
		{
			Fail(TEXT("USimSubsystem, UWireSubsystem or UOrdersSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(WiresSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		WiresSmokeVar(TEXT("Sky.Hour"), 10.0f);
		colony::Sim* const Sim = const_cast<colony::Sim*>(B->GetSim());
		State->Home = Sim->stockpileCell() ? *Sim->stockpileCell() : colony::CellPos{128, 128, 0};
		const colony::CellPos H = State->Home;
		for (int32 Y = H.y + 8; Y <= H.y + 34; ++Y)
		{
			for (int32 X = H.x - 10; X <= H.x + 100; ++X)
			{
				const colony::CellPos C{X, Y, 0};
				if (Sim->map().inBounds(C) && Sim->plants().has(C) && Sim->defs().get(Sim->plants().defAt(C)).defName() != "Plant_Grass")
				{
					Sim->plants().remove(C);
				}
			}
		}
		B->Submit(colony::UnlockResearchCommand{"Electricity"});
		const auto Spawn = [B](const char* Def, colony::CellPos Cell, colony::Rot4 Rot)
		{
			colony::SpawnThingCommand Command;
			Command.def = Def;
			Command.cell = Cell;
			Command.rot = Rot;
			Command.count = 1;
			B->Submit(Command);
		};
		const int32 Y = H.y + 20;
		State->Line = {colony::CellPos{H.x, Y, 0}, colony::CellPos{H.x + 9, Y, 0}, colony::CellPos{H.x + 21, Y + 1, 0}, colony::CellPos{H.x + 46, Y, 0},
			colony::CellPos{H.x + 74, Y, 0}, colony::CellPos{H.x + 86, Y, 0}};
		const char* const Kinds[] = {"WoodFiredGenerator", "PowerPost", "UtilityPole", "UtilityPole", "PowerPylon", "Wall"};
		// The span between the post and the first utility pole is the post's 14 m; the last goes to the wall's own bracket.
		for (int32 I = 0; I < State->Line.Num(); ++I)
		{
			Spawn(Kinds[I], State->Line[I], I >= 1 && I <= 4 ? colony::Rot4::East : colony::Rot4::North);  // the arms square to the line
		}
		for (int32 I = 0; I < 5; ++I)
		{
			B->StepOnce();
		}
		LookAt(State->Line[2], 13.0, 40.0, 1.7, 5.0);
	};
	Phases.Add(MoveTemp(Setup));

	// The build menu reads a new game's list in its own tick, so the tool is picked a phase after the game starts.
	FPhase Line;
	Line.Name = TEXT("wires_line");
	Line.WarmupSeconds = 5.0f;
	Line.MeasureSeconds = 3.0f;
	Line.Setup = [=, this]()
	{
		USimSubsystem* const B = Bridge();
		if (!B || !B->GetSim() || State->Line.IsEmpty())
		{
			Fail(TEXT("wires_line: the scene was not laid out"));
			return;
		}
		colony::Sim* const Sim = const_cast<colony::Sim*>(B->GetSim());
		// The tool itself: every click must be taken.
		if (!Orders()->SelectBuilding(TEXT("WireTool")) || !Orders()->IsWireTool())
		{
			Fail(TEXT("wires_line: the hanging wire can't be picked from the build menu"));
			return;
		}
		for (const colony::CellPos& Cell : State->Line)
		{
			State->ClicksRefused += Wires()->ClickAt(Cell) ? 0 : 1;
			B->StepOnce();
		}
		Wires()->EndLine();
		Orders()->CancelTool();
		for (const colony::Wire& Wire : std::vector<colony::Wire>(Sim->wires().all()))
		{
			Sim->wires().finish(Wire.id);
		}
		B->StepOnce();
		if (UBuildingSubsystem* Buildings = GetWorld()->GetSubsystem<UBuildingSubsystem>())
		{
			Buildings->Refresh();
		}
		B->SetSpeed(1);
		LookAt(State->Line[2], 13.0, 40.0, 1.7, 5.0);
	};
	Line.Verify = [=, this]()
	{
		const FWireStats& S = Wires()->GetStats();
		if (!S.bArt || S.Missing > 0)
		{
			Fail(FString::Printf(TEXT("wires_line: the wire's art is not made (steps codex-models, codex-art, wire-art): %d fittings missing"), S.Missing));
		}
		if (State->ClicksRefused > 0 || S.Strung != State->Line.Num() - 1)
		{
			Fail(FString::Printf(TEXT("wires_line: %d of %d wires hang, %d clicks refused (%s)"), S.Strung, State->Line.Num() - 1, State->ClicksRefused, *Orders()->GetLastMessage()));
		}
		PhaseNumbers.Add(TEXT("wires"), S.Strung);
		PhaseNumbers.Add(TEXT("fittings"), S.Fittings);
		PhaseNumbers.Add(TEXT("wireMs"), S.LastMs);
	};
	Phases.Add(MoveTemp(Line));

	FPhase Storm;
	Storm.Name = TEXT("wires_storm");
	Storm.WarmupSeconds = 3.0f;
	Storm.MeasureSeconds = 3.0f;
	Storm.Setup = [=, this]()
	{
		WiresSmokeVar(TEXT("Wind.Force"), 2.6f);
		WiresSmokeVar(TEXT("Wind.ForceDir"), 90.0f);
		const colony::CellPos Mid{(State->Line[2].x + State->Line[3].x) / 2, State->Line[2].y, 0};
		LookAt(Mid, 18.0, 15.0, 1.7, 6.0);
	};
	Phases.Add(MoveTemp(Storm));

	FPhase Close;
	Close.Name = TEXT("wires_close");
	Close.WarmupSeconds = 2.0f;
	Close.MeasureSeconds = 1.0f;
	Close.Setup = [=, this]()
	{
		WiresSmokeVar(TEXT("Wind.Force"), -1.0f);
		WiresSmokeVar(TEXT("Wind.ForceDir"), -1.0f);
		LookAt(State->Line[1], 2.6, 120.0, 4.2, 4.3);
	};
	Phases.Add(MoveTemp(Close));

	// A builder strings one more wire: up, along with the free end, up again.
	FPhase Build;
	Build.Name = TEXT("wires_builder");
	Build.WarmupSeconds = 1.0f;
	Build.MeasureSeconds = 45.0f;
	Build.Setup = [=, this]()
	{
		USimSubsystem* const B = Bridge();
		colony::Sim* const Sim = const_cast<colony::Sim*>(B->GetSim());
		const colony::CellPos A{State->Home.x + 4, State->Home.y + 12, 0};
		const colony::CellPos C{A.x + 11, A.y, 0};
		Sim->things().spawn("PowerPost", A, 1, colony::Rot4::East);
		Sim->things().spawn("PowerPost", C, 1, colony::Rot4::East);
		Sim->things().spawn("Copper", colony::CellPos{A.x + 2, A.y - 3, 0}, 30);
		B->Submit(colony::WireCommand{colony::WireAction::Place, A, C, 0});
		// Everybody works all day, building first.
		for (const colony::Entity Pawn : Sim->things().registry().view<const colony::Colonist>())
		{
			for (int32 Hour = 0; Hour < 24; ++Hour)
			{
				B->Submit(colony::SetScheduleCommand{Pawn, Hour, colony::ScheduleKind::Work});
			}
			B->Submit(colony::SetWorkPriorityCommand{Pawn, "Construction", 1});
		}
		B->SetSpeed(3);
		LookAt(colony::CellPos{A.x + 5, A.y, 0}, 11.0, 60.0, 1.8, 2.4);
	};
	Build.OnFrame = [=, this]()
	{
		for (const colony::WireHandView& Hand : Bridge()->GetCurrentSnapshot().wireHands)
		{
			State->bClimbed = State->bClimbed || Hand.pose.lift > 1.0f;
			State->bCarried = State->bCarried || Hand.pose.carrying;
			State->HighestM = FMath::Max(State->HighestM, Hand.pose.lift);
		}
	};
	Build.Verify = [=, this]()
	{
		if (!State->bClimbed || !State->bCarried)
		{
			Fail(FString::Printf(TEXT("wires_builder: no builder strung it in time (climbed %d, carried %d)"), State->bClimbed ? 1 : 0, State->bCarried ? 1 : 0));
		}
		PhaseNumbers.Add(TEXT("highestFeetM"), State->HighestM);
	};
	Phases.Add(MoveTemp(Build));

	FPhase Torn;
	Torn.Name = TEXT("wires_torn");
	Torn.WarmupSeconds = 1.0f;
	Torn.MeasureSeconds = 6.0f;
	Torn.Setup = [=, this]()
	{
		USimSubsystem* const B = Bridge();
		colony::Sim* const Sim = const_cast<colony::Sim*>(B->GetSim());
		B->SetSpeed(1);
		if (!Sim->wires().all().empty())
		{
			Sim->wires().hurt(Sim->wires().all().front().id, 1000.0f, 0.4f, "the smoke test cut it");
		}
		LookAt(colony::CellPos{State->Line[0].x + 5, State->Line[0].y, 0}, 7.0, 75.0, 1.7, 1.6);
	};
	Torn.Verify = [=, this]()
	{
		const FWireStats& S = Wires()->GetStats();
		if (S.Ropes < 2)
		{
			Fail(FString::Printf(TEXT("wires_torn: %d loose ends hang, 2 expected"), S.Ropes));
		}
		PhaseNumbers.Add(TEXT("sparks"), S.Sparks);
		PhaseNumbers.Add(TEXT("wireMs"), S.LastMs);
	};
	Phases.Add(MoveTemp(Torn));
}
