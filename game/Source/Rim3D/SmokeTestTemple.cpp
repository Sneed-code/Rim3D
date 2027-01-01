// Smoke test `temple` (docs/design/great-temple.md): the main character goes into the great temple by developer travel, every kind of
// room is looked at from eye height, a gate goes up, and home by the fade a quest ends with. Nothing here depends on the frame rate; what the pictures look
// like is for a person to judge.
#include "SmokeTest.h"

#include "ColonyHudSubsystem.h"
#include "GreatTempleSubsystem.h"
#include "HomeReturnSubsystem.h"
#include "ImperialDeckSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "TerrainSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/ShipDeck.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

namespace
{
	const FVector TempleSmokeOrigin(2100000.0, -1800000.0, 0.0);
}

void USmokeTestSubsystem::BuildTemplePhases()
{
	MaxPhaseStep = 0.1f;
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto Temple = [this]() { return GetWorld()->GetSubsystem<UGreatTempleSubsystem>(); };

	FPhase Start;
	Start.Name = TEXT("temple_start");
	Start.WarmupSeconds = 3.0f;
	Start.MeasureSeconds = 1.0f;
	Start.Setup = [=, this]()
	{
		USimSubsystem* const B = Bridge();
		if (!B || !Prot() || !Hud() || !Temple())
		{
			Fail(TEXT("A subsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		B->SetWorldOrigin(TempleSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		for (int32 I = 0; I < 5; ++I)
		{
			B->StepOnce();
		}
		Prot()->EnterDirectMode();
		Hud()->ToggleDevOption(true);
		Hud()->ToggleDevOption(false);
	};
	Phases.Add(Start);

	FPhase Porch;
	Porch.Name = TEXT("temple_porch");
	Porch.WarmupSeconds = 15.0f;
	Porch.MeasureSeconds = 4.0f;
	Porch.Setup = [=, this]()
	{
		const colony::Sim* const Colony = Bridge()->GetColonySim();
		const int32 Tile = Colony && Colony->world() ? colony::templeDeckTile(*Colony->world(), Colony->defs()) : -1;
		if (Tile < 0 || !Hud()->DevTravelTo(Tile))
		{
			Fail(TEXT("temple_porch: the way in was refused"));
		}
	};
	Porch.Verify = [=, this]()
	{
		const colony::Sim* const Sim = Bridge()->GetSim();
		if (!Sim || !Sim->shipDeck() || !Temple()->IsShown())
		{
			Fail(TEXT("temple_porch: the temple isn't drawn"));
			return;
		}
		const FGreatTempleStats& S = Temple()->GetStats();
		PhaseNumbers.Add(TEXT("pieces"), S.Instances);
		PhaseNumbers.Add(TEXT("lamps"), S.Lamps);
		PhaseNumbers.Add(TEXT("litLamps"), S.LitLamps);
		PhaseNumbers.Add(TEXT("drawMs"), S.DrawMs);
		if (S.Missing.Num() > 0)
		{
			Fail(FString::Printf(TEXT("temple_porch: %d models are missing (art step temple-kit-art): %s"), S.Missing.Num(), *FString::Join(S.Missing, TEXT(", "))));
		}
		const colony::Entity Me = Sim->controlledPawn();
		if (!Prot()->IsDirectMode() || Me == colony::kNoEntity || Prot()->GetControlled() != Me)
		{
			Fail(TEXT("temple_porch: the player doesn't walk the main character there"));
		}
		if (GetWorld()->GetSubsystem<UImperialDeckSubsystem>()->IsShown())
		{
			Fail(TEXT("temple_porch: the cruiser's rooms are drawn here too"));
		}
		if (Temple()->GetFlames().IsEmpty())
		{
			Fail(TEXT("temple_porch: no bowl burns at the door"));
		}
		if (Sim->sites().sites().empty() || !Sim->sites().sites().front().entered)
		{
			Fail(TEXT("temple_porch: the temple doesn't notice somebody has come in"));
		}
		const AActor* const Ground = GetWorld()->GetSubsystem<UTerrainSubsystem>()->GetTerrainActor();
		if (Ground && !Ground->IsHidden())
		{
			Fail(TEXT("temple_porch: the map's ground is drawn through the floor"));
		}
	};
	Phases.Add(Porch);

	// One room of each kind, from a corner at eye height towards the other. Which of them there are differs from world to world.
	for (const TCHAR* const Role : {TEXT("hall"), TEXT("round"), TEXT("shrine"), TEXT("scrolls"), TEXT("stores"), TEXT("bones"), TEXT("water"), TEXT("stair"), TEXT("loculi"), TEXT("sarcophagi"), TEXT("guardian"), TEXT("white")})
	{
		FPhase Phase;
		Phase.Name = FString::Printf(TEXT("temple_%s"), Role);
		Phase.WarmupSeconds = 5.0f;
		Phase.MeasureSeconds = 3.0f;
		const FString Kind = Role;
		Phase.Setup = [=, this]()
		{
			FBox Room(ForceInit);
			if (!Temple()->FindRoom(Kind, Room))
			{
				Notes.Add(FString::Printf(TEXT("temple_%s: this world's temple has none"), *Kind));
				return;
			}
			const FVector Size = Room.GetSize();
			const FVector Eye(Room.Min.X + Size.X * 0.30, Room.Min.Y + Size.Y * 0.12, Room.Min.Z + 170.0);
			const FVector At(Room.Min.X + Size.X * 0.56, Room.Min.Y + Size.Y * 0.90, Room.Min.Z + (Kind == TEXT("stair") ? -350.0 : Size.X > 2500.0 ? 450.0 : 190.0));
			ViewFrom(Eye, (At - Eye).Rotation());
			Camera->GetCameraComponent()->SetFieldOfView(84.0f);
		};
		Phase.Verify = [=, this]() { PhaseNumbers.Add(TEXT("litLamps"), Temple()->GetStats().LitLamps); };
		Phases.Add(Phase);
	}

	FPhase Gate;
	Gate.Name = TEXT("temple_gate");
	Gate.WarmupSeconds = 1.0f;
	Gate.MeasureSeconds = 1.0f;
	Gate.Setup = [=, this]()
	{
		if (!Temple()->RehearseGate(TEXT("great")))
		{
			Fail(TEXT("temple_gate: the great gate has no model"));
		}
	};
	Gate.Ready = [=, this]() { return Temple()->GetStats().Moving == 0; };
	Gate.Verify = [=, this]()
	{
		if (Temple()->GetStats().Moved < 1 || Temple()->GetStats().Moving > 0)
		{
			Fail(TEXT("temple_gate: the gate never came to an end"));
		}
	};
	Phases.Add(Gate);

	// The way home as the quest ends it: black, everybody moved meanwhile, and light again. Waits for the sim, not for a clock.
	FPhase Home;
	Home.Name = TEXT("temple_home");
	Home.WarmupSeconds = 2.0f;
	Home.MeasureSeconds = 4.0f;
	Home.Setup = [=, this]()
	{
		colony::QuestCommand Order;
		Order.action = "come_home";
		Order.kind = "Story_OpenEye";
		Bridge()->Submit(Order);
		Bridge()->StepOnce();
		if (!Bridge()->GetColonySim()->homeReturn())
		{
			Fail(TEXT("temple_home: nobody is fetched home"));
		}
	};
	Home.Ready = [=, this]() { return !Bridge()->GetColonySim()->homeReturn(); };
	Home.Verify = [=, this]()
	{
		const AActor* const Ground = GetWorld()->GetSubsystem<UTerrainSubsystem>()->GetTerrainActor();
		if (Temple()->IsShown() || (Ground && Ground->IsHidden()))
		{
			Fail(TEXT("temple_home: the temple is still drawn, or the ground at home isn't"));
		}
		const UHomeReturnSubsystem* const Return = GetWorld()->GetSubsystem<UHomeReturnSubsystem>();
		PhaseNumbers.Add(TEXT("darkest"), Return->GetDarkest());
		if (Return->GetDarkest() < 1.0f || Return->GetDark() > 0.0f)
		{
			Fail(TEXT("temple_home: the picture never went black, or never came back"));
		}
		const colony::Sim* const Colony = Bridge()->GetColonySim();
		if (Colony->controlledPawn() == colony::kNoEntity || Prot()->GetControlled() != Colony->controlledPawn())
		{
			Fail(TEXT("temple_home: the player doesn't walk the main character at home"));
		}
	};
	Phases.Add(Home);
}
