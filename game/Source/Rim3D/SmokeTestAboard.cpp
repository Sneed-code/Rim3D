// Smoke test `aboard` (docs/design/imperial-ship.md "Aboard"): the main character goes aboard the imperial cruiser by developer
// travel, stands in its hangar in third person, every room is looked at from eye height,
// and home again. Nothing here depends on the frame rate; the frame times are written down, not judged.
#include "SmokeTest.h"

#include "ColonyHudSubsystem.h"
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
	const FVector AboardSmokeOrigin(2100000.0, -1500000.0, 0.0);

	/** Eye and target in metres on the deck's map (data/ships/imperial_deck.json). */
	struct FAboardSmokeView
	{
		const TCHAR* Name;
		FVector Eye;
		FVector At;
		float Fov;
	};
}

void USmokeTestSubsystem::BuildAboardPhases()
{
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto Deck = [this]() { return GetWorld()->GetSubsystem<UImperialDeckSubsystem>(); };

	FPhase Start;
	Start.Name = TEXT("aboard_start");
	Start.WarmupSeconds = 3.0f;
	Start.MeasureSeconds = 1.0f;
	Start.Setup = [=, this]()
	{
		USimSubsystem* const B = Bridge();
		if (!B || !Prot() || !Hud() || !Deck())
		{
			Fail(TEXT("A subsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		B->SetWorldOrigin(AboardSmokeOrigin);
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

	FPhase Hangar;
	Hangar.Name = TEXT("aboard_hangar");
	Hangar.WarmupSeconds = 15.0f;
	Hangar.MeasureSeconds = 4.0f;
	Hangar.Setup = [=, this]()
	{
		const colony::Sim* const Colony = Bridge()->GetColonySim();
		const int32 Tile = Colony && Colony->world() ? colony::shipDeckTile(*Colony->world(), Colony->defs()) : -1;
		if (Tile < 0 || !Hud()->DevTravelTo(Tile))
		{
			Fail(TEXT("aboard_hangar: the way aboard was refused"));
		}
	};
	Hangar.Verify = [=, this]()
	{
		const colony::Sim* const Sim = Bridge()->GetSim();
		if (!Sim || !Sim->shipDeck() || !Deck()->IsShown())
		{
			Fail(TEXT("aboard_hangar: the ship's deck isn't drawn"));
			return;
		}
		const FImperialDeckStats& S = Deck()->GetStats();
		PhaseNumbers.Add(TEXT("pieces"), S.Instances);
		PhaseNumbers.Add(TEXT("lamps"), S.Lamps);
		PhaseNumbers.Add(TEXT("litLamps"), S.LitLamps);
		PhaseNumbers.Add(TEXT("drawMs"), S.DrawMs);
		if (S.Missing.Num() > 0)
		{
			Fail(FString::Printf(TEXT("aboard_hangar: %d models are missing (art step imperial-art): %s"), S.Missing.Num(), *FString::Join(S.Missing, TEXT(", "))));
		}
		const colony::Entity Me = Sim->controlledPawn();
		if (!Prot()->IsDirectMode() || Me == colony::kNoEntity || Prot()->GetControlled() != Me)
		{
			Fail(TEXT("aboard_hangar: the player doesn't walk the main character there"));
		}
		if (Sim->sites().sites().empty() || !Sim->sites().sites().front().entered)
		{
			Fail(TEXT("aboard_hangar: the ship doesn't notice somebody has come aboard"));
		}
		const AActor* const Ground = GetWorld()->GetSubsystem<UTerrainSubsystem>()->GetTerrainActor();
		if (Ground && !Ground->IsHidden())
		{
			Fail(TEXT("aboard_hangar: the map's ground is drawn through the deck"));
		}
	};
	Phases.Add(Hangar);

	// Every room from eye height, and the passages; the views of the preview pictures.
	static const FAboardSmokeView Views[] = {
		{TEXT("hangar"), {40.80, 58.60, 1.70}, {58.00, 65.20, 2.20}, 74.0f},
		{TEXT("hangar_door"), {57.40, 61.60, 1.68}, {63.50, 64.40, 1.35}, 66.0f},
		{TEXT("ring"), {63.10, 72.40, 1.68}, {63.80, 62.00, 1.40}, 70.0f},
		{TEXT("crossing"), {73.20, 58.90, 1.68}, {77.40, 58.30, 1.35}, 74.0f},
		{TEXT("bridge_door"), {69.60, 60.90, 1.68}, {70.10, 51.00, 1.45}, 66.0f},
		{TEXT("bridge"), {68.20, 54.40, 1.72}, {70.60, 41.50, 1.45}, 74.0f},
		{TEXT("armoury"), {69.00, 61.70, 1.68}, {70.60, 68.20, 1.25}, 74.0f},
		{TEXT("mess"), {81.10, 61.80, 1.68}, {85.60, 68.60, 1.20}, 74.0f},
		{TEXT("engine"), {75.70, 80.40, 1.70}, {68.80, 85.60, 2.90}, 78.0f},
		{TEXT("engine_door"), {69.30, 74.00, 1.68}, {70.20, 83.00, 2.20}, 68.0f},
		{TEXT("quarters"), {83.50, 78.20, 1.68}, {84.30, 85.00, 1.15}, 74.0f},
	};
	for (const FAboardSmokeView& View : Views)
	{
		FPhase Phase;
		Phase.Name = FString::Printf(TEXT("aboard_%s"), View.Name);
		Phase.WarmupSeconds = 5.0f;
		Phase.MeasureSeconds = 3.0f;
		Phase.Setup = [=, this]()
		{
			const FVector Zero = Bridge()->SimToWorld(0.0f, 0.0f, 0);
			ViewFrom(Zero + View.Eye * 100.0, (View.At - View.Eye).Rotation());
			Camera->GetCameraComponent()->SetFieldOfView(View.Fov);
		};
		Phase.Verify = [=, this]() { PhaseNumbers.Add(TEXT("litLamps"), Deck()->GetStats().LitLamps); };
		Phases.Add(Phase);
	}

	FPhase Home;
	Home.Name = TEXT("aboard_home");
	Home.WarmupSeconds = 6.0f;
	Home.MeasureSeconds = 1.0f;
	Home.Setup = [=, this]()
	{
		if (!Hud()->DevTravelTo(-1))
		{
			Fail(TEXT("aboard_home: the way home was refused"));
		}
	};
	Home.Verify = [=, this]()
	{
		const AActor* const Ground = GetWorld()->GetSubsystem<UTerrainSubsystem>()->GetTerrainActor();
		if (Deck()->IsShown() || (Ground && Ground->IsHidden()))
		{
			Fail(TEXT("aboard_home: the ship is still drawn, or the ground at home isn't"));
		}
	};
	Phases.Add(Home);
}
