// Smoke test `devtravel` (docs/design/dev-travel.md): the main character, walked in third person, is put in a town at once, then
// in an enemy town with "Nobody turns hostile" on, and home again; each time the game draws the right map and the player walks
// on. Nothing here depends on the frame rate.
#include "SmokeTest.h"

#include "ArenaShowSubsystem.h"
#include "CityBreakView.h"
#include "ColonyHudSubsystem.h"
#include "DistrictSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "TownChildrenSubsystem.h"

#include "GameFramework/PlayerController.h"

#include "ColonySim/Arena.h"
#include "ColonySim/CityBreak.h"
#include "ColonySim/CityDamage.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/FastTravel.h"
#include "ColonySim/Health.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <vector>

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
		// The colonist as drawn; the protagonist's own actor is the camera behind their shoulder.
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		const ASimPawnActor* Drawn = Pawns ? Pawns->FindPawn(Me) : nullptr;
		if (!Drawn)
		{
			Fail(FString::Printf(TEXT("%s: the main character isn't drawn"), Phase));
			return;
		}
		const FVector Have = Drawn->GetActorLocation();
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
	// Fast travel (docs/design/fast-travel.md): the town is unlocked now; home and back by the player's own buttons.
	const auto Fast = [=, this](const TCHAR* Phase, uint32 Point)
	{
		FString WhyNot;
		if (!Hud()->FastTravelTo(Point, WhyNot))
		{
			Fail(FString::Printf(TEXT("%s: fast travel was refused: %s"), Phase, *WhyNot));
		}
	};
	AddPhase(TEXT("devtravel_fasthome"), [=]() { Fast(TEXT("devtravel_fasthome"), colony::kBasePoint); }, 5.0f, 1.0f,
		[=]() { CheckWalking(TEXT("devtravel_fasthome"), -1); });
	AddPhase(TEXT("devtravel_fastback"), [=, this]()
	{
		const std::vector<colony::TravelPoint>& Points = Bridge()->GetColonySim()->fastTravel().points;
		const auto Town = std::find_if(Points.begin(), Points.end(), [&](const colony::TravelPoint& P) { return P.tile == State->Friend; });
		if (Town == Points.end())
		{
			Fail(TEXT("devtravel_fastback: the visited town is no fast travel point"));
			return;
		}
		Fast(TEXT("devtravel_fastback"), Town->id);
	}, 8.0f, 1.0f, [=]() { CheckTown(TEXT("devtravel_fastback"), State->Friend); });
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

	// Home from there, and back to the landmark the square is (docs/design/fast-travel.md): in the same district, on clear ground.
	AddPhase(TEXT("devtravel_cityhome"), [=]() { Fast(TEXT("devtravel_cityhome"), colony::kBasePoint); }, 5.0f, 1.0f,
		[=]() { CheckWalking(TEXT("devtravel_cityhome"), -1); });
	AddPhase(TEXT("devtravel_landmark"), [=, this]()
	{
		const std::vector<colony::TravelPoint>& Points = Bridge()->GetColonySim()->fastTravel().points;
		const auto Mark = std::find_if(Points.begin(), Points.end(), [&](const colony::TravelPoint& P) { return P.tile == State->City && P.kind == colony::TravelPointKind::Landmark; });
		if (Mark == Points.end())
		{
			Fail(TEXT("devtravel_landmark: standing on the city's square unlocked no landmark"));
			return;
		}
		Fast(TEXT("devtravel_landmark"), Mark->id);
	}, 15.0f, 2.0f, [=]() { CheckTown(TEXT("devtravel_landmark"), State->City); });

	// A house of the city is blown open a street away (docs/design/city-breaking.md): what the sim says goes, goes from the picture.
	AddPhase(TEXT("devtravel_break"), [=, this]()
	{
		colony::Sim* const Here = const_cast<colony::Sim*>(Bridge()->GetSim());
		const colony::CityDamage* const Damage = Here ? Here->cityDamage() : nullptr;
		if (!Damage)
		{
			Fail(TEXT("devtravel_break: the city can't be broken: data/city/breaking.json"));
			return;
		}
		const colony::Position& Me = Here->things().registry().get<colony::Position>(Here->controlledPawn());
		const colony::district::Breaking::House* Best = nullptr;
		double Least = 1.0e9;
		for (const colony::district::Breaking::House& House : Damage->breaking().houses())
		{
			const double Far = FMath::Sqrt(FMath::Square(House.x + Damage->originX() - Me.x) + FMath::Square(House.y + Damage->originY() - Me.y));
			if (Far > 28.0 && Far < Least && House.ns > 1)
			{
				Least = Far;
				Best = &House;
			}
		}
		if (!Best)
		{
			Fail(TEXT("devtravel_break: no house near the square"));
			return;
		}
		const double Turned = FMath::DegreesToRadians(Best->yaw);
		const double Out = -Best->d * 0.5 - 0.4;  // before its front
		colony::Explosion Ex;
		Ex.x = static_cast<float>(Best->x + Damage->originX() - Out * FMath::Sin(Turned));
		Ex.y = static_cast<float>(Best->y + Damage->originY() + Out * FMath::Cos(Turned));
		Ex.z = Damage->originZ() + 2.0f;
		Ex.radius = 4.0f;
		Ex.damage = 60.0f;
		Ex.damageType = Here->defs().idOf("DamageTypes", "Bomb");
		Ex.seed = 7;
		Here->combat().explode(Ex);
		const FVector At = Bridge()->SimToWorld(Ex.x, Ex.y, 0) + FVector(0.0, 0.0, 200.0);
		const FVector Eye = At + FVector(FMath::Sin(Turned), -FMath::Cos(Turned), 0.25) * 1600.0;
		ViewFrom(Eye, (At - Eye).Rotation());
	}, 6.0f, 4.0f, [=, this]()
	{
		const UCityBreakView* const View = GetWorld()->GetSubsystem<UCityBreakView>();
		if (!View || View->GetStats().Taken == 0 || View->GetStats().Put == 0)
		{
			Fail(TEXT("devtravel_break: nothing of the house was seen to break"));
			return;
		}
		const FCityBreakStats& S = View->GetStats();
		if (S.Missing > 0)
		{
			Fail(FString::Printf(TEXT("devtravel_break: %d models are missing (art step district-art)"), S.Missing));
		}
		Notes.Add(FString::Printf(TEXT("devtravel_break: %d steps, %d pieces gone, %d not drawn, %d put, %d bits, %d falls, worst %.1f ms"), S.Ops, S.Taken, S.Lost, S.Put, S.Bits, S.Falls,
			S.WorstMs));
	});

	// The stadium (docs/design/arena.md): from a seat low in the stands, pit fighters on the sand, the screens on their match and
	// the neighbours in their seats as real people.
	const TSharedRef<TWeakObjectPtr<AActor>> Before = MakeShared<TWeakObjectPtr<AActor>>();
	const TSharedRef<int32> SheetsBefore = MakeShared<int32>(0);
	AddPhase(TEXT("devtravel_arena"), [=, this]()
	{
		const UDistrictSubsystem* const District = GetWorld()->GetSubsystem<UDistrictSubsystem>();
		const UArenaShowSubsystem* const Show = GetWorld()->GetSubsystem<UArenaShowSubsystem>();
		const colony::ArenaView& Arena = Bridge()->GetCurrentSnapshot().arena;
		if (!Arena.open || !District || !Show || District->GetSeats().IsEmpty() || District->GetScreens().IsEmpty())
		{
			Fail(TEXT("devtravel_arena: no match, no spectators or no screens in the stadium"));
			return;
		}
		const FVector Pit = Bridge()->SimToWorld(Arena.x, Arena.y, 0);
		const FDistrictSeat* Seat = nullptr;
		for (const FDistrictSeat& Other : District->GetSeats())
		{
			// The fourth row or so: the nearest one 3 to 5 m over the sand.
			const double Up = Other.At.Z - Pit.Z;
			if (Up > 300.0 && Up < 500.0 && (!Seat || FVector::DistSquared2D(Other.At, Pit) < FVector::DistSquared2D(Seat->At, Pit)))
			{
				Seat = &Other;
			}
		}
		Seat = Seat ? Seat : &District->GetSeats()[0];
		if (const APlayerController* const Player = GetWorld()->GetFirstPlayerController())
		{
			*Before = Player->GetViewTarget();
		}
		*SheetsBefore = Show->GetStats().Sheets;
		// Behind that spectator, looking down on the sand, with the screens over it.
		const FVector Back = (Seat->At - Pit).GetSafeNormal2D();
		const FVector Eye = Seat->At + Back * 130.0 + FVector(0.0, 0.0, 235.0);
		ViewFrom(Eye, (Pit + FVector(0.0, 0.0, 350.0) - Eye).Rotation());
	}, 20.0f, 6.0f, [=, this]()
	{
		const UArenaShowSubsystem* const Show = GetWorld()->GetSubsystem<UArenaShowSubsystem>();
		const FArenaShowStats& S = Show->GetStats();
		const colony::ArenaView& Arena = Bridge()->GetCurrentSnapshot().arena;
		const USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>();
		const bool bHigher = Sky && Sky->GetQualityLevel() > 0;
		if (!Arena.open || Arena.fighters[0].name.empty() || Arena.fighters[1].name.empty())
		{
			Fail(TEXT("devtravel_arena: the match has no two fighters"));
		}
		if (!Show->IsScreenInSight() || S.Sheets <= *SheetsBefore)
		{
			Fail(TEXT("devtravel_arena: the screens don't follow the match"));
		}
		if (bHigher && S.PitShots == 0)
		{
			Fail(TEXT("devtravel_arena: the pit's camera took no picture"));
		}
		if (bHigher && S.NearFans == 0)
		{
			Fail(TEXT("devtravel_arena: no spectator close by is a real person"));
		}
		PhaseNumbers.Add(TEXT("sheets"), S.Sheets);
		PhaseNumbers.Add(TEXT("sheetMs"), S.SheetMs);
		PhaseNumbers.Add(TEXT("pitShots"), S.PitShots);
		PhaseNumbers.Add(TEXT("portraits"), S.Portraits);
		PhaseNumbers.Add(TEXT("nearFans"), S.NearFans);
		Notes.Add(FString::Printf(TEXT("devtravel_arena: bout %d, round %d, %d to %d points; %d sheets (%.2f ms), %d pit pictures, %d cuts, %d faces, %d real spectators"), Arena.bout + 1,
			Arena.round, Arena.fighters[0].points, Arena.fighters[1].points, S.Sheets, S.SheetMs, S.PitShots, S.Cuts, S.Portraits, S.NearFans));
		if (APlayerController* const Player = GetWorld()->GetFirstPlayerController(); Player && Before->IsValid())
		{
			Player->SetViewTarget(Before->Get());
		}
	});

	// The town's few children (docs/design/town-children.md), if any is out of doors now: each has its model and is drawn.
	AddPhase(TEXT("devtravel_children"), [=, this]()
	{
		if (const APlayerController* const Player = GetWorld()->GetFirstPlayerController())
		{
			*Before = Player->GetViewTarget();
		}
		if (const std::vector<colony::TownChildView>& Children = Bridge()->GetCurrentSnapshot().children; !Children.empty())
		{
			const FVector At = Bridge()->GetWorldOrigin() + FVector(Children[0].x, Children[0].y, Children[0].z) * 100.0;
			const FVector Eye = At + FVector(520.0, 260.0, 190.0);
			ViewFrom(Eye, (At + FVector(0.0, 0.0, 70.0) - Eye).Rotation());
		}
	}, 3.0f, 2.0f, [=, this]()
	{
		const UTownChildrenSubsystem* const Drawer = GetWorld()->GetSubsystem<UTownChildrenSubsystem>();
		const int32 Out = static_cast<int32>(Bridge()->GetCurrentSnapshot().children.size());
		if (Out > 0 && (!Drawer || !Drawer->HasAllArt() || Drawer->GetDrawn() == 0))
		{
			Fail(TEXT("devtravel_children: a child of the town has no model or clip"));
		}
		Notes.Add(FString::Printf(TEXT("devtravel_children: %d out of doors, %d drawn"), Out, Drawer ? Drawer->GetDrawn() : 0));
		if (APlayerController* const Player = GetWorld()->GetFirstPlayerController(); Player && Before->IsValid())
		{
			Player->SetViewTarget(Before->Get());
		}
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
