// Smoke test `devevents` (docs/design/dev-events.md): from the Developer options a raid comes where the player looks and is drawn,
// landing craft on their way down are taken back without a crash, a cluster falls and goes, and the page itself is there.
// Then what took the gun range's and the battle's place: a weapon with ammo, a target, two sides that fight. Those only record
// until they have passed once (docs/setup/record-only-checks.md). Nothing here depends on the frame rate.
#include "SmokeTest.h"

#include "ColonyHudSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "Engine/World.h"

#include "ColonySim/Combat.h"
#include "ColonySim/DevEvents.h"
#include "ColonySim/Falls.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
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
		TArray<colony::Entity> Targets;
		TArray<colony::Entity> Fighters;
		TArray<FVector2D> TargetsAt;
	};

	template <typename Mark>
	void DevEventSmokeMarked(const colony::Sim& Sim, TArray<colony::Entity>& Out)
	{
		Out.Reset();
		for (const auto [E, Kind] : Sim.things().registry().view<const colony::Thing>().each())
		{
			if (Sim.things().registry().all_of<Mark>(E) && Sim.things().spawned(E))
			{
				Out.Add(E);
			}
		}
	}

	int32 DevEventSmokeDrawn(UWorld* World, const TArray<colony::Entity>& Who)
	{
		const USimPawnSubsystem* Pawns = World->GetSubsystem<USimPawnSubsystem>();
		int32 Drawn = 0;
		for (const colony::Entity E : Who)
		{
			Drawn += Pawns && Pawns->FindPawn(E) ? 1 : 0;
		}
		return Drawn;
	}

	int32 DevEventSmokeHurt(const colony::Sim& Sim, const TArray<colony::Entity>& Who)
	{
		int32 Hurt = 0;
		for (const colony::Entity E : Who)
		{
			const colony::Health* Body = Sim.things().registry().valid(E) ? Sim.things().registry().try_get<colony::Health>(E) : nullptr;
			Hurt += !Body || Body->dead || !Body->injuries.empty() ? 1 : 0;
		}
		return Hurt;
	}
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

	// ---- In place of the gun range and the battle. These write down what is wrong and don't fail the test yet. ----
	const auto Record = [this](const FString& Wrong) { Notes.Add(TEXT("DEV FIGHT CHECK (advisory): ") + Wrong); };

	// The page with every weapon, open, then one of them by the page's own order.
	AddPhase(TEXT("devevents_weapons_page"), [=]() { Hud()->OpenDevWeapons(); }, 1.0f, 1.0f, [=, this]()
	{
		FBox2D Rect;
		if (!Hud()->GetButtonRect(TEXT("Back"), Rect))
		{
			Record(TEXT("the weapon page has no \"Back\" button"));
		}
		Hud()->SetGameMenuOpen(false);
		Hud()->GiveDevWeapon(TEXT("Gun_AssaultRifle"));
	});

	AddPhase(TEXT("devevents_armed"), []() {}, 1.5f, 1.0f, [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		const colony::Entity Hero = Sim->controlledPawn();
		const colony::Gear* Gear = Hero != colony::kNoEntity ? Sim->things().registry().try_get<colony::Gear>(Hero) : nullptr;
		const colony::Thing* Held = Gear && Sim->things().registry().valid(Gear->weapon) ? Sim->things().registry().try_get<colony::Thing>(Gear->weapon) : nullptr;
		const FString Name = Held ? FString(UTF8_TO_TCHAR(Sim->defs().get(Held->def).defName().c_str())) : FString(TEXT("nothing"));
		const int32 Rounds = Held ? Sim->combat().roundsLeft(Hero) : 0;
		if (Name != TEXT("Gun_AssaultRifle") || Rounds <= 0)
		{
			Record(FString::Printf(TEXT("asked for an assault rifle, in the hands: %s with %d rounds"), *Name, Rounds));
		}
		Notes.Add(FString::Printf(TEXT("devevents_armed: %s, %d rounds"), *Name, Rounds));
	});

	AddPhase(TEXT("devevents_targets"), [=, this]()
	{
		Hud()->PickDevEvent(TEXT("fight:targets"));
		if (!Hud()->FireDevEvent())
		{
			Record(TEXT("no targets: ") + Hud()->GetDevEventSaid());
		}
		const colony::Sim* Sim = Bridge()->GetSim();
		DevEventSmokeMarked<colony::DevStill>(*Sim, State->Targets);
		State->TargetsAt.Reset();
		for (const colony::Entity E : State->Targets)
		{
			const colony::Position& At = Sim->things().registry().get<colony::Position>(E);
			State->TargetsAt.Add(FVector2D(At.x, At.y));
		}
	}, 4.0f, 2.0f, [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		double Moved = 0.0;
		for (int32 I = 0; I < State->Targets.Num(); ++I)
		{
			if (const colony::Position* At = Sim->things().spawned(State->Targets[I]) ? Sim->things().registry().try_get<colony::Position>(State->Targets[I]) : nullptr)
			{
				Moved = FMath::Max(Moved, FVector2D::Distance(FVector2D(At->x, At->y), State->TargetsAt[I]));
			}
		}
		const int32 Drawn = DevEventSmokeDrawn(GetWorld(), State->Targets);
		if (State->Targets.IsEmpty() || Drawn < State->Targets.Num() || Moved > 0.5)
		{
			Record(FString::Printf(TEXT("%d targets, %d drawn, one moved %.2f m"), State->Targets.Num(), Drawn, Moved));
		}
		Notes.Add(FString::Printf(TEXT("devevents_targets: %d targets, %d drawn, moved %.2f m at most"), State->Targets.Num(), Drawn, Moved));
		Hud()->ClearDevEvents(0);
	});

	// Two sides, chosen on the open page so its own headings and the head count are drawn too.
	AddPhase(TEXT("devevents_sides_page"), [=]()
	{
		Hud()->OpenDevEvents();
		Hud()->PickDevEvent(TEXT("fight:sides"));
		Hud()->SetDevEventChoicesForTest(TEXT("Pirate"), TEXT("Concord"), 0);
	}, 1.0f, 1.0f, [=, this]()
	{
		FBox2D Rect;
		if (!Hud()->GetButtonRect(TEXT("Make it happen now"), Rect))
		{
			Record(TEXT("the page can't start a fight between two sides"));
		}
		Hud()->SetGameMenuOpen(false);
		if (!Hud()->FireDevEvent())
		{
			Record(TEXT("no fight: ") + Hud()->GetDevEventSaid());
		}
		DevEventSmokeMarked<colony::DevApart>(*Bridge()->GetSim(), State->Fighters);
	});

	AddPhase(TEXT("devevents_sides"), []() {}, 25.0f, 2.0f, [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		const int32 Drawn = DevEventSmokeDrawn(GetWorld(), State->Fighters);
		const int32 Hurt = DevEventSmokeHurt(*Sim, State->Fighters);
		int32 AtColony = 0;
		for (const colony::Entity E : State->Fighters)
		{
			const colony::Fighter* F = Sim->things().registry().valid(E) ? Sim->things().registry().try_get<colony::Fighter>(E) : nullptr;
			AtColony += F && F->target != colony::kNoEntity && Sim->things().exists(F->target) && Sim->fighters().factionOf(F->target) == colony::kPlayerFaction ? 1 : 0;
		}
		if (State->Fighters.Num() != 30 || Drawn == 0 || Hurt == 0 || AtColony > 0)
		{
			Record(FString::Printf(TEXT("%d fighters, %d drawn, %d hurt after 25 s, %d aim at the colony"), State->Fighters.Num(), Drawn, Hurt, AtColony));
		}
		Notes.Add(FString::Printf(TEXT("devevents_sides: %d fighters, %d drawn, %d hurt"), State->Fighters.Num(), Drawn, Hurt));
		Hud()->ClearDevEvents(0);
		TArray<colony::Entity> Rest;
		DevEventSmokeMarked<colony::DevApart>(*Sim, Rest);
		if (!Rest.IsEmpty())
		{
			Record(FString::Printf(TEXT("%d fighters are still there after clearing"), Rest.Num()));
		}
	});
}
