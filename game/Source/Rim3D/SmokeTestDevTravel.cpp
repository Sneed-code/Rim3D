// Smoke test `devtravel` (docs/design/dev-travel.md): the main character, walked in third person, is put in a town at once, then
// in an enemy town with "Nobody turns hostile" on, and home again; each time the game draws the right map and the player walks
// on. Nothing here depends on the frame rate.
#include "SmokeTest.h"

#include "ColonyHudSubsystem.h"
#include "DistrictSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/CityGround.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

namespace
{
	const FVector DevTravelSmokeOrigin(-2500000.0, 1800000.0, 0.0);

	struct FDevTravelSmokeState
	{
		int32 Friend = -1;
		int32 Enemy = -1;
		int32 City = -1;
	};

	int32 DevTravelSmokeTown(const colony::Sim& Sim, bool bHostile)
	{
		for (const colony::WorldSettlement& S : Sim.world()->settlements())
		{
			const colony::Def* Faction = Sim.defs().find("Factions", S.faction);
			if (Faction && Faction->count("pawnKinds") > 0 && Sim.trade().hostile(S.faction) == bHostile && Sim.world()->canVisit(S.tile))
			{
				return S.tile;
			}
		}
		return -1;
	}
}

void USmokeTestSubsystem::BuildDevTravelPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FDevTravelSmokeState> State = MakeShared<FDevTravelSmokeState>();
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
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };

	// The player walks the main character on the map that is drawn, and it is whole.
	const auto CheckWalking = [=, this](const TCHAR* Phase, int32 WantTile)
	{
		const colony::Sim* Sim = Bridge()->GetSim();
		if (Bridge()->GetViewedTile() != WantTile)
		{
			Fail(FString::Printf(TEXT("%s: the game draws the map of tile %d, not %d"), Phase, Bridge()->GetViewedTile(), WantTile));
			return;
		}
		const colony::Entity Me = Sim->controlledPawn();
		if (!Prot()->IsDirectMode() || Me == colony::kNoEntity || Prot()->GetControlled() != Me)
		{
			Fail(FString::Printf(TEXT("%s: the player doesn't walk the main character there"), Phase));
			return;
		}
		const colony::Position& At = Sim->things().registry().get<colony::Position>(Me);
		const FVector Want = Bridge()->SimToWorld(At.x, At.y, 0);
		const FVector Have = Prot()->GetBody()->GetActorLocation();
		if (FVector::Dist2D(Want, Have) > 300.0)
		{
			Fail(FString::Printf(TEXT("%s: the body stands %.0f cm from where the game has it"), Phase, FVector::Dist2D(Want, Have)));
		}
		if (!Sim->things().registry().get<colony::Health>(Me).injuries.empty())
		{
			Fail(FString::Printf(TEXT("%s: hurt, with \"Can't be hurt\" on"), Phase));
		}
	};

	AddPhase(TEXT("devtravel_start"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Prot() || !Hud())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem or UColonyHudSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		B->SetWorldOrigin(DevTravelSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		for (int32 I = 0; I < 5; ++I)
		{
			B->StepOnce();
		}
		State->Friend = DevTravelSmokeTown(*B->GetColonySim(), false);
		State->Enemy = DevTravelSmokeTown(*B->GetColonySim(), true);
		if (State->Friend < 0 || State->Enemy < 0)
		{
			Fail(TEXT("devtravel_start: the world lacks a friendly or an enemy town"));
		}
		Prot()->EnterDirectMode();
		Hud()->ToggleDevOption(true);
		Hud()->ToggleDevOption(false);
	}, 3.0f, 1.0f, [=, this]()
	{
		const colony::DevOptions& Dev = Bridge()->GetColonySim()->devOptions();
		if (!Dev.safe || !Dev.peace)
		{
			Fail(TEXT("devtravel_start: the switches didn't go on"));
		}
		CheckWalking(TEXT("devtravel_start"), -1);
	});

	const auto GoTo = [=, this](const TCHAR* Phase, int32 Tile)
	{
		const double Before = FPlatformTime::Seconds();
		if (!Hud()->DevTravelTo(Tile))
		{
			Fail(FString::Printf(TEXT("%s: the travel was refused"), Phase));
		}
		Notes.Add(FString::Printf(TEXT("%s: tile %d in %.0f ms"), Phase, Tile, (FPlatformTime::Seconds() - Before) * 1000.0));
	};
	const auto CheckTown = [=, this](const TCHAR* Phase, int32 Tile)
	{
		CheckWalking(Phase, Tile);
		const colony::Sim* There = Bridge()->GetSim();
		bool bStaying = false;
		for (const colony::Visit& Visit : There->trade().state().visits)
		{
			bStaying = bStaying || (Visit.kind == colony::VisitKind::Settlement && Visit.phase == colony::VisitPhase::Staying);
		}
		if (!bStaying)
		{
			Fail(FString::Printf(TEXT("%s: the town's people don't go about in peace"), Phase));
		}
	};

	AddPhase(TEXT("devtravel_town"), [=]() { GoTo(TEXT("devtravel_town"), State->Friend); }, 8.0f, 2.0f,
		[=]() { CheckTown(TEXT("devtravel_town"), State->Friend); });
	AddPhase(TEXT("devtravel_enemy"), [=]() { GoTo(TEXT("devtravel_enemy"), State->Enemy); }, 8.0f, 2.0f,
		[=]() { CheckTown(TEXT("devtravel_enemy"), State->Enemy); });

	// Thalassa: the district drawn over its map, seen by the main character on the square.
	AddPhase(TEXT("devtravel_city"), [=, this]()
	{
		const colony::Sim* const Colony = Bridge()->GetColonySim();
		State->City = colony::cityTile(*Colony->world(), Colony->defs());
		GoTo(TEXT("devtravel_city"), State->City);
	}, 15.0f, 4.0f, [=, this]()
	{
		CheckTown(TEXT("devtravel_city"), State->City);
		const UDistrictSubsystem* const District = GetWorld()->GetSubsystem<UDistrictSubsystem>();
		if (!Bridge()->GetSim()->city() || !District || District->GetStats().Instances < 1000)
		{
			Fail(TEXT("devtravel_city: the city isn't drawn on its map"));
			return;
		}
		const FDistrictStats& S = District->GetStats();
		Notes.Add(FString::Printf(TEXT("devtravel_city: %d pieces, rules %.0f ms, drawing %.0f ms, %d models missing"), S.Instances, S.RulesMs, S.DrawMs, S.Missing.Num()));
	});

	// The travel page itself, for the picture.
	AddPhase(TEXT("devtravel_menu"), [=]()
	{
		Hud()->SetGameMenuOpen(true);
		Hud()->SetGameMenuPageForTest(3);
	}, 1.0f, 1.0f, [=, this]()
	{
		FBox2D Rect;
		if (!Hud()->GetButtonRect(TEXT("Go home"), Rect) || !Hud()->GetButtonRect(TEXT("Pick a tile on the world map"), Rect))
		{
			Fail(TEXT("devtravel_menu: the travel page has no \"Go home\" or world map button"));
		}
		Hud()->SetGameMenuOpen(false);
	});

	AddPhase(TEXT("devtravel_home"), [=]() { GoTo(TEXT("devtravel_home"), -1); }, 5.0f, 1.5f, [=, this]()
	{
		CheckWalking(TEXT("devtravel_home"), -1);
		const UDistrictSubsystem* const District = GetWorld()->GetSubsystem<UDistrictSubsystem>();
		if (District && District->GetStats().Instances > 0)
		{
			Fail(TEXT("devtravel_home: the city is still drawn at home"));
		}
	});
}
