// Smoke test `party`: the player's party (docs/design/party.md). People are put in it with the key's own work, come when they are
// called, keep up with a walk, and dig when he digs. The sim is stepped by hand, so the frame rate does not matter. New: what
// people do is only written down (PARTY CHECK in the notes) until it has passed once on the PC (docs/setup/record-only-checks.md).
#include "SmokeTest.h"

#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "PartyPanelSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/JobType.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector PartySmokeOrigin(-790000.0, 120000.0, 0.0);

	struct FPartySmokeState
	{
		colony::Entity Hero = colony::kNoEntity;
		TArray<colony::Entity> Others;
	};
}

void USmokeTestSubsystem::BuildPartyPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FPartySmokeState> State = MakeShared<FPartySmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Panel = [this]() { return GetWorld()->GetSubsystem<UPartyPanelSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto Farthest = [=, this]()
	{
		const colony::Snapshot& Snap = Bridge()->GetCurrentSnapshot();
		const colony::ThingView* Me = Snap.find(State->Hero);
		float Far = 0.0f;
		for (const colony::Entity One : State->Others)
		{
			const colony::ThingView* View = Snap.find(One);
			Far = Me && View ? FMath::Max(Far, FMath::Sqrt(FMath::Square(View->x - Me->x) + FMath::Square(View->y - Me->y))) : 1000.0f;
		}
		return Far;
	};

	// 1. Selected, the key: in. Again: out. The window lists who is in.
	FPhase Join;
	Join.Name = TEXT("party_join");
	Join.WarmupSeconds = 3.0f;
	Join.MeasureSeconds = 1.0f;
	Join.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Panel() || !Overseer())
		{
			Fail(TEXT("USimSubsystem, UPartyPanelSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 256;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(PartySmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		if (!Overseer()->EnterOverseerMode())
		{
			Fail(TEXT("The overseer camera did not start"));
			return;
		}
		B->StepOnce();
		for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
		{
			const colony::Colonist* Person = View.category == colony::ThingCategory::Pawn && View.faction == 1 ? B->GetSim()->colonistOf(View.id) : nullptr;
			if (Person && Person->protagonist)
			{
				State->Hero = View.id;
			}
			else if (Person)
			{
				State->Others.Add(View.id);
			}
		}
		if (State->Hero == colony::kNoEntity || State->Others.Num() < 2)
		{
			Fail(TEXT("party_join: the start has no main character or fewer than two others"));
			return;
		}
		const colony::ThingView Me = *B->GetCurrentSnapshot().find(State->Hero);
		if (AOverseerPawn* Camera = Overseer()->GetOverseerPawn())
		{
			Camera->ResetView();
			Camera->FocusOn(B->SimToWorld(Me.x, Me.y, 0));
			Camera->SnapCamera();
		}
		Overseer()->SelectThings(State->Others);
		Panel()->PressPartyKey();
		const auto In = [=, this]() { return static_cast<int32>(Bridge()->GetColonySim()->party().size()); };
		if (In() != State->Others.Num())
		{
			Fail(FString::Printf(TEXT("party_join: %d selected, %d in the party"), State->Others.Num(), In()));
		}
		Panel()->PressPartyKey();
		if (In() != 0)
		{
			Fail(TEXT("party_join: the key pressed again did not let them go"));
		}
		Panel()->PressPartyKey();
		Panel()->SetOpen(true);
	};
	Join.Verify = [=, this]()
	{
		const FPartyPanelStats& Stats = Panel()->GetStats();
		if (Stats.WindowFrames == 0 || Stats.Rows != State->Others.Num())
		{
			Fail(FString::Printf(TEXT("party_join: the window drew %d frames and %d rows, wanted %d rows"), Stats.WindowFrames, Stats.Rows, State->Others.Num()));
		}
	};
	Phases.Add(MoveTemp(Join));

	// 2. Called, they come; he walks off, they keep up.
	FPhase Follow;
	Follow.Name = TEXT("party_follow");
	Follow.WarmupSeconds = 4.0f;
	Follow.MeasureSeconds = 1.0f;
	Follow.Setup = [=, this]()
	{
		if (State->Others.IsEmpty())
		{
			return;
		}
		USimSubsystem* B = Bridge();
		Panel()->SetOpen(false);
		Panel()->SetCalled(true);
		if (!GetWorld()->GetSubsystem<UProtagonistSubsystem>()->EnterDirectMode(State->Hero))
		{
			Fail(TEXT("party_follow: could not walk the main character"));
			return;
		}
		for (int32 Step = 0; Step < 1500 && Farthest() > 9.0f; ++Step)
		{
			B->StepOnce();
		}
		if (Farthest() > 9.0f)
		{
			Notes.Add(FString::Printf(TEXT("PARTY CHECK (advisory): called, the farthest of them is still %.1f m away"), Farthest()));
		}
		// The four ways in turn, whichever is open, 20 m.
		const FVector2D Ways[] = {FVector2D(1.0, 0.0), FVector2D(0.0, 1.0), FVector2D(-1.0, 0.0), FVector2D(0.0, -1.0)};
		float Worst = 0.0f;
		float Gone = 0.0f;
		for (const FVector2D& Way : Ways)
		{
			for (int32 Step = 0; Step < 200 && Gone < 20.0f; ++Step)
			{
				const colony::ThingView Me = *B->GetCurrentSnapshot().find(State->Hero);
				B->Submit(colony::DirectMoveCommand{State->Hero, Me.x + static_cast<float>(Way.X) * 0.13f, Me.y + static_cast<float>(Way.Y) * 0.13f});
				B->StepOnce();
				const colony::ThingView* Now = B->GetCurrentSnapshot().find(State->Hero);
				const float Moved = Now ? FMath::Abs(Now->x - Me.x) + FMath::Abs(Now->y - Me.y) : 0.0f;
				if (Moved < 0.02f)
				{
					break;
				}
				Gone += Moved;
				Worst = FMath::Max(Worst, Farthest());
			}
		}
		if (Worst > 18.0f)
		{
			Notes.Add(FString::Printf(TEXT("PARTY CHECK (advisory): on a walk of %.0f m the farthest of them was %.1f m behind"), Gone, Worst));
		}
		Notes.Add(FString::Printf(TEXT("party_follow: walked %.0f m, farthest behind %.1f m"), Gone, Worst));
		B->SetSpeed(1);
	};
	Follow.Verify = [=, this]()
	{
		if (!State->Others.IsEmpty() && Panel()->GetStats().LineFrames == 0)
		{
			Fail(TEXT("party_follow: the party's line was not drawn while walking"));
		}
	};
	Phases.Add(MoveTemp(Follow));

	// 3. He digs at a rock face, they dig beside him.
	FPhase Dig;
	Dig.Name = TEXT("party_dig");
	Dig.WarmupSeconds = 4.0f;
	Dig.MeasureSeconds = 1.0f;
	Dig.Setup = [=, this]()
	{
		if (State->Others.IsEmpty())
		{
			return;
		}
		USimSubsystem* B = Bridge();
		B->SetSpeed(0);
		colony::Sim& Sim = *const_cast<colony::Sim*>(B->GetSim());
		const colony::ThingView Me = *B->GetCurrentSnapshot().find(State->Hero);
		const int32 CX = FMath::FloorToInt32(Me.x);
		const int32 CY = FMath::FloorToInt32(Me.y);
		colony::CellPos Face{-1, -1, 0};
		for (int32 DY = 2; DY <= 4; ++DY)
		{
			for (int32 DX = -5; DX <= 5; ++DX)
			{
				const colony::CellPos Cell{CX + DX, CY + DY, 0};
				bool bEmpty = Sim.map().inBounds(Cell) && Sim.map().walkable(Cell) && Sim.map().buildingAt(Cell) == colony::kNoEntity;
				for (const colony::ThingView& View : B->GetCurrentSnapshot().things)
				{
					bEmpty = bEmpty && !(View.category == colony::ThingCategory::Pawn && FMath::FloorToInt32(View.x) == Cell.x && FMath::FloorToInt32(View.y) == Cell.y);
				}
				if (bEmpty)
				{
					Sim.mineables().place(Cell, Sim.defs().idOf("Things", "Rock_Sandstone"));
					Face = DY == 2 && (Face.x < 0 || FMath::Abs(DX) < FMath::Abs(Face.x - CX)) ? Cell : Face;
				}
			}
		}
		if (Face.x < 0)
		{
			Notes.Add(TEXT("PARTY CHECK (advisory): no room for a rock face where they stand"));
			return;
		}
		B->Submit(colony::HandsOnCommand{State->Hero, colony::HandsOnMode::Work, colony::kNoEntity, Face});
		int32 Digging = 0;
		for (int32 Step = 0; Step < 900 && Digging == 0; ++Step)
		{
			B->StepOnce();
			for (const colony::Entity One : State->Others)
			{
				const colony::ThingView* View = B->GetCurrentSnapshot().find(One);
				Digging += View && View->job == colony::JobType::Mine ? 1 : 0;
			}
		}
		Notes.Add(Digging > 0 ? FString(TEXT("party_dig: they dig where he digs")) : FString(TEXT("PARTY CHECK (advisory): he dug and nobody dug with him")));
		B->SetSpeed(1);
	};
	Phases.Add(MoveTemp(Dig));
}
