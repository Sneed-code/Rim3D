// Smoke test `devevents` (docs/design/dev-events.md): from the Developer options a raid comes where the player looks and is drawn,
// landing craft on their way down are taken back without a crash, a cluster falls and goes, and the page itself is there.
// Nothing here depends on the frame rate.
#include "SmokeTest.h"

#include "ColonyHudSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "Engine/World.h"

#include "ColonySim/DevEvents.h"
#include "ColonySim/Falls.h"
#include "ColonySim/Landing.h"
#include "ColonySim/MechClusters.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector DevEventSmokeOrigin(-2100000.0, 1400000.0, 0.0);

	struct FDevEventSmokeState
	{
		TArray<colony::Entity> Raiders;
	};
}

void USmokeTestSubsystem::BuildDevEventPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FDevEventSmokeState> State = MakeShared<FDevEventSmokeState>();
	const auto AddPhase = [this](const TCHAR* Name, TFunction<void()> Setup, float Warm, float Measure, TFunction<void()> Check)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = Warm;
		Phase.MeasureSeconds = Measure;
		Phase.Verify = MoveTemp(Check);
		Phases.Add(MoveTemp(Phase));
	};
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto Fire = [=, this](const TCHAR* Phase, const TCHAR* Key, const TCHAR* Faction, const TCHAR* Way, int32 Place)
	{
		Hud()->PickDevEvent(Key);
		Hud()->SetDevEventChoicesForTest(Faction, Way, Place);
		if (!Hud()->FireDevEvent())
		{
			Fail(FString::Printf(TEXT("%s: %s"), Phase, *Hud()->GetDevEventSaid()));
		}
	};

	AddPhase(TEXT("devevents_raid"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* Protagonist = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (!B || !Hud() || !Protagonist)
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem or UColonyHudSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 160;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		B->SetWorldOrigin(DevEventSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		for (int32 I = 0; I < 5; ++I)
		{
			B->StepOnce();
		}
		Protagonist->EnterDirectMode();
		Hud()->ToggleDevOption(true);  // the main character can't be hurt while it looks on
		Fire(TEXT("devevents_raid"), TEXT("incident:RaidEnemy"), TEXT("Pirate"), TEXT("Assault"), 0);
		for (const auto [E, R] : B->GetSim()->things().registry().view<const colony::Raider>().each())
		{
			State->Raiders.Add(E);
		}
	}, 4.0f, 1.0f, [=, this]()
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		int32 Drawn = 0;
		for (const colony::Entity E : State->Raiders)
		{
			Drawn += Pawns && Pawns->FindPawn(E) ? 1 : 0;
		}
		if (State->Raiders.IsEmpty() || Drawn == 0)
		{
			Fail(FString::Printf(TEXT("devevents_raid: %d raiders came, %d are drawn"), State->Raiders.Num(), Drawn));
		}
		if (Bridge()->GetSim()->devEventRecords().size() != 1)
		{
			Fail(TEXT("devevents_raid: the menu doesn't list what it made"));
		}
		Notes.Add(FString::Printf(TEXT("devevents_raid: %d raiders, %d drawn"), State->Raiders.Num(), Drawn));
	});

	AddPhase(TEXT("devevents_clear"), [=]() { Hud()->ClearDevEvents(0); }, 2.0f, 1.0f, [=, this]()
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		for (const colony::Entity E : State->Raiders)
		{
			if (Bridge()->GetSim()->things().exists(E) || (Pawns && Pawns->FindPawn(E)))
			{
				Fail(TEXT("devevents_clear: a raider is still there"));
				break;
			}
		}
		if (!Bridge()->GetSim()->devEventRecords().empty())
		{
			Fail(TEXT("devevents_clear: the list isn't empty"));
		}
	});

	AddPhase(TEXT("devevents_landers"), [=]()
	{
		// A lander sets down only where nothing taller than grass stands, and this map is a wood.
		colony::Sim* const Sim = const_cast<colony::Sim*>(Bridge()->GetSim());
		for (int32 Y = 0; Sim && Y < Sim->map().height(); ++Y)
		{
			for (int32 X = 0; X < Sim->map().width(); ++X)
			{
				const colony::CellPos Cell{X, Y, 0};
				if (Sim->plants().has(Cell) && Sim->defs().get(Sim->plants().defAt(Cell)).defName() != "Plant_Grass")
				{
					Sim->plants().remove(Cell);
				}
			}
		}
		Fire(TEXT("devevents_landers"), TEXT("incident:RaidEnemy"), TEXT("Concord"), TEXT("Landers"), 0);
	}, 3.0f, 1.0f, [=, this]()
	{
		if (Bridge()->GetSim()->landing().shuttles().empty())
		{
			Fail(TEXT("devevents_landers: no landing craft on its way"));
		}
		Hud()->ClearDevEvents(0);  // out of the air
		if (!Bridge()->GetSim()->landing().shuttles().empty() || !Bridge()->GetSim()->raids().state().squads.empty())
		{
			Fail(TEXT("devevents_landers: the landing craft or its people are still coming"));
		}
	});

	AddPhase(TEXT("devevents_cluster"), [=]() { Fire(TEXT("devevents_cluster"), TEXT("incident:RemnantCluster"), TEXT(""), TEXT(""), 0); }, 12.0f, 1.0f, [=, this]()
	{
		if (Bridge()->GetSim()->clusters().clusters().empty())
		{
			Fail(TEXT("devevents_cluster: no cluster fell"));
		}
		Hud()->ClearDevEnemies();
		if (!Bridge()->GetSim()->clusters().clusters().empty() || !Bridge()->GetSim()->clusters().falls().empty())
		{
			Fail(TEXT("devevents_cluster: the cluster is still there"));
		}
	});

	// The page itself, for the picture.
	AddPhase(TEXT("devevents_menu"), [=]()
	{
		Hud()->OpenDevEvents();
		Hud()->PickDevEvent(TEXT("incident:RaidEnemy"));
		Hud()->SetDevEventChoicesForTest(TEXT("Pirate"), TEXT(""), 0);
	}, 1.0f, 1.0f, [=, this]()
	{
		FBox2D Rect;
		if (!Hud()->GetButtonRect(TEXT("Make it happen now"), Rect) || !Hud()->GetButtonRect(TEXT("Remove every enemy on this map"), Rect))
		{
			Fail(TEXT("devevents_menu: the page has no \"Make it happen now\" or \"Remove every enemy on this map\" button"));
		}
		Hud()->SetGameMenuOpen(false);
	});
}
