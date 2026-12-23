// Smoke test `screens` (docs/design/travel-screen.md, defence-screen.md): the trip window and the Defence window and gun tiles,
// driven by the calls their buttons make. A trade town is visited on foot and left again for home; then a colony gets its
// roles, a post and a shelter, and a mortar fires one shell at a picked point. The clock stands still (speed 0) and the sim is
// stepped by hand, so nothing here depends on the frame rate.
#include "SmokeTest.h"

#include "ColonyHudSubsystem.h"
#include "DefensePanelSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"
#include "TravelPanelSubsystem.h"
#include "WorldScreenSubsystem.h"

#include "ColonySim/Artillery.h"
#include "ColonySim/Caravans.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <cmath>
#include <string>

namespace
{
	const FVector ScreensSmokeOrigin(-2700000.0, 1100000.0, 0.0);

	struct FScreensSmokeState
	{
		int32 Tile = -1;
		int32 Frames = 0;
		int32 Circles = 0;
		colony::Entity Gunner = colony::kNoEntity;
		colony::Entity Mortar = colony::kNoEntity;
		colony::CellPos Mark;
		bool bLanded = false;
	};

	bool ScreensSmokeStepUntil(USimSubsystem& Bridge, colony::EventType Type, int32 Limit, colony::Event* Out = nullptr)
	{
		colony::Sim* Sim = const_cast<colony::Sim*>(Bridge.GetColonySim());
		for (int32 Step = 0; Step < Limit; ++Step)
		{
			Sim->step();
			for (const colony::Event& Each : Sim->events())
			{
				if (Each.type == Type)
				{
					if (Out)
					{
						*Out = Each;
					}
					Bridge.StepOnce();  // the snapshot catches up
					return true;
				}
			}
		}
		return false;
	}

	/** The nearest town that trades and can be walked to. */
	int32 ScreensSmokeTown(const colony::Sim& Sim)
	{
		const colony::World& World = *Sim.world();
		int32 Best = -1;
		double Least = 0.0;
		for (int32 Tile = 0; Tile < World.tileCount(); ++Tile)
		{
			const int32 Settlement = World.tile(Tile).settlement;
			if (Settlement == colony::kNoSettlement || Tile == World.startTile() || !World.canVisit(Tile))
			{
				continue;
			}
			const int32 Across = FMath::Abs(World.tileX(Tile) - World.tileX(World.startTile()));
			const int32 Down = FMath::Abs(World.tileY(Tile) - World.tileY(World.startTile()));
			if (FMath::Min(Across, World.width() - Across) > 12 || Down > 12)
			{
				continue;
			}
			const std::string& Faction = World.settlements()[static_cast<size_t>(Settlement)].faction;
			const colony::Def* Def = Sim.defs().find("Factions", Faction);
			if (!Def || !Def->flag("canTrade") || Sim.trade().relation(Faction) == colony::Relation::Hostile)
			{
				continue;
			}
			const double Seconds = Sim.caravans().travelSeconds(World.startTile(), Tile, 1.0);
			if (Seconds > 0.0 && (Best < 0 || Seconds < Least))
			{
				Best = Tile;
				Least = Seconds;
			}
		}
		return Best;
	}
}

void USmokeTestSubsystem::BuildScreensPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FScreensSmokeState> State = MakeShared<FScreensSmokeState>();
	const auto AddPhase = [this](const TCHAR* Name, TFunction<void()> Setup, TFunction<void()> Check)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = 1.5f;
		Phase.MeasureSeconds = 1.0f;
		Phase.Verify = MoveTemp(Check);
		Phases.Add(MoveTemp(Phase));
	};
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto Travel = [this]() { return GetWorld()->GetSubsystem<UTravelPanelSubsystem>(); };
	const auto Defence = [this]() { return GetWorld()->GetSubsystem<UDefensePanelSubsystem>(); };
	const auto Hud = [this]() { return GetWorld()->GetSubsystem<UColonyHudSubsystem>(); };
	const auto WorldScreen = [this]() { return GetWorld()->GetSubsystem<UWorldScreenSubsystem>(); };
	const auto Start = [=, this](bool bWorld) -> bool
	{
		if (!Bridge() || !Overseer() || !Travel() || !Defence() || !Hud() || !WorldScreen())
		{
			Fail(TEXT("screens: a subsystem did not start"));
			return false;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = bWorld;
		Options.bFlatMap = !bWorld;
		Bridge()->SetWorldOrigin(ScreensSmokeOrigin);
		if (!Bridge()->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return false;
		}
		Bridge()->SetSpeed(0);
		Overseer()->EnterOverseerMode();
		return true;
	};
	const auto CameraAt = [=, this](float X, float Y, float Zoom)
	{
		if (AOverseerPawn* Cam = Overseer()->GetOverseerPawn())
		{
			Cam->ResetView();
			Cam->Zoom(Zoom);
			Cam->FocusOn(Bridge()->SimToWorld(X, Y, 0));
			Cam->SnapCamera();
		}
	};

	// 1. The world map, with the way to send people on its right (it picks the colony's tile when a new game shows).
	AddPhase(TEXT("screens_map"), [=, this]()
	{
		if (Start(true))
		{
			Bridge()->StepOnce();
			WorldScreen()->SetOpen(true);
			State->Frames = Travel()->GetStats().SectionFrames;
		}
	}, [=, this]()
	{
		if (Travel()->GetStats().SectionFrames == State->Frames)
		{
			Fail(TEXT("screens_map: the world map has no Travel part"));
		}
	});

	// 2. The trip window: two people, silver and food for the nearest town that trades, and Send can be pressed.
	AddPhase(TEXT("screens_trip"), [=, this]()
	{
		State->Tile = ScreensSmokeTown(*Bridge()->GetColonySim());
		if (State->Tile < 0 || !Travel()->OpenPlanner(State->Tile))
		{
			Fail(TEXT("screens_trip: no town to walk to, or the trip window didn't open"));
			return;
		}
		TArray<colony::Entity> People;
		Travel()->GetPeople(People);
		int32 Going = 0;
		for (const colony::Entity Pawn : People)
		{
			const colony::Colonist* Colonist = Bridge()->GetSim()->colonistOf(Pawn);
			if (Going < 2 && Colonist && !Colonist->protagonist)
			{
				Travel()->SetPerson(Pawn, true);
				++Going;
			}
		}
		for (const FTravelGoods& Kind : TArray<FTravelGoods>(Travel()->GetGoods()))
		{
			if (Bridge()->GetSim()->defs().get(Kind.Def).defName() == "Silver")
			{
				Travel()->SetStacks(Kind.Def, 1);
			}
		}
		Travel()->PackFood();
		State->Frames = Travel()->GetStats().PlannerFrames;
	}, [=, this]()
	{
		const colony::TravelPlan Plan = Travel()->GetPlan();
		Notes.Add(FString::Printf(TEXT("screens_trip: tile %d, %d people, %.1f of %.1f kg, %.1f hours, food for %.1f days"), State->Tile, Plan.people, Plan.massKg,
			Plan.capacityKg, Plan.seconds / colony::kSecondsPerHour, Plan.foodDays));
		if (!Plan.ok() || Plan.people != 2 || Travel()->GetTarget() != State->Tile)
		{
			Fail(FString::Printf(TEXT("screens_trip: the trip can't go: %s"), UTF8_TO_TCHAR(Plan.problem.c_str())));
		}
		if (Travel()->GetStats().PlannerFrames == State->Frames || !Travel()->GetStats().bSendEnabled)
		{
			Fail(TEXT("screens_trip: the trip window wasn't drawn with its Send button ready"));
		}
	});

	// 3. Send: they walk off the map and are drawn on the road.
	AddPhase(TEXT("screens_road"), [=, this]()
	{
		if (!Travel()->Send())
		{
			Fail(TEXT("screens_road: Send refused"));
			return;
		}
		if (!ScreensSmokeStepUntil(*Bridge(), colony::EventType::CaravanDeparted, 13 * colony::kSecondsPerHour))
		{
			Fail(TEXT("screens_road: they never left the map"));
		}
	}, [=, this]()
	{
		if (Travel()->GetStats().TripsOnMap < 1)
		{
			Fail(TEXT("screens_road: the caravan isn't drawn on the world map"));
		}
	});

	// 4. They arrive, go in, and the game looks at them there.
	AddPhase(TEXT("screens_town"), [=, this]()
	{
		if (!ScreensSmokeStepUntil(*Bridge(), colony::EventType::CaravanArrived, 12 * colony::kSecondsPerDay) || Bridge()->GetColonySim()->caravans().caravans().empty())
		{
			Fail(TEXT("screens_town: the caravan never arrived"));
			return;
		}
		if (!Travel()->OrderCaravan(Bridge()->GetColonySim()->caravans().caravans().front().id, TEXT("Visit")))
		{
			Fail(TEXT("screens_town: Go in refused"));
			return;
		}
		Bridge()->StepOnce();
		if (!Travel()->LookAt(State->Tile))
		{
			Fail(TEXT("screens_town: the town's map isn't there to look at"));
		}
	}, [=, this]()
	{
		TArray<colony::Entity> There;
		Travel()->GetPeople(There);
		if (Bridge()->GetSim() == Bridge()->GetColonySim() || There.Num() != 2)
		{
			Fail(FString::Printf(TEXT("screens_town: %d of 2 people on the map looked at"), There.Num()));
		}
	});

	// 5. Bring them home with the same window.
	AddPhase(TEXT("screens_home"), [=, this]()
	{
		if (!Travel()->BringHome(State->Tile) || !Travel()->Send())
		{
			Fail(FString::Printf(TEXT("screens_home: they can't go home: %s"), UTF8_TO_TCHAR(Travel()->GetPlan().problem.c_str())));
			return;
		}
		if (!ScreensSmokeStepUntil(*Bridge(), colony::EventType::CaravanEntered, 12 * colony::kSecondsPerDay))
		{
			Fail(TEXT("screens_home: they never came home"));
		}
		Travel()->LookAt(-1);
	}, [=, this]()
	{
		if (Bridge()->GetSim() != Bridge()->GetColonySim() || !Bridge()->GetColonySim()->caravans().caravans().empty())
		{
			Fail(TEXT("screens_home: not back at the colony"));
		}
		WorldScreen()->SetOpen(false);
	});

	// 6. The Defence window: a role, a post and a shelter.
	AddPhase(TEXT("screens_defence"), [=, this]()
	{
		if (!Start(false))
		{
			return;
		}
		colony::Sim* Sim = const_cast<colony::Sim*>(Bridge()->GetColonySim());
		TArray<colony::Entity> People;
		for (const auto [Pawn, Colonist] : Sim->things().registry().view<const colony::Colonist>().each())
		{
			if (!Colonist.protagonist && Sim->things().spawned(Pawn))
			{
				People.Add(Pawn);
			}
		}
		People.Sort();
		if (People.Num() < 2)
		{
			Fail(TEXT("screens_defence: too few colonists"));
			return;
		}
		const colony::Position At = Sim->things().registry().get<colony::Position>(People[0]);
		const int32 X = FMath::FloorToInt32(At.x);
		const int32 Y = FMath::FloorToInt32(At.y);
		// A room of 5 x 5 west of them, and a loaded mortar in the open.
		for (int32 Row = 0; Row < 7; ++Row)
		{
			for (int32 Column = 0; Column < 7; ++Column)
			{
				if (Row == 0 || Column == 0 || Row == 6 || Column == 6)
				{
					Sim->things().spawn(Column == 6 && Row == 3 ? "Door" : "Wall", colony::CellPos{X - 18 + Column, Y - 3 + Row, 0});
				}
			}
		}
		State->Mortar = Sim->things().spawn("Turret_Mortar", colony::CellPos{X + 4, Y + 8, 0});
		Sim->jobs().fuel().add(State->Mortar, 1);
		// Somebody who may fire it (not one incapable of violence); the other takes shelter.
		std::string WhyNot;
		if (!Sim->artillery().checkMan(State->Mortar, People[0], WhyNot))
		{
			People.Swap(0, 1);
		}
		State->Gunner = People[0];
		State->Mark = colony::CellPos{X + 4, Y - 32, 0};
		Bridge()->StepOnce();
		Hud()->OpenScreen(EHudScreen::Defence);
		State->Frames = Defence()->GetStats().WindowFrames;
		const bool bShelter = Defence()->MarkShelter(colony::CellPos{X - 15, Y, 0});
		const bool bRole = Defence()->SetRole(People[1], 1);
		const bool bPost = Defence()->SetPost(People[0], colony::CellPos{X + 2, Y + 2, 0});
		if (!bShelter || !bRole || !bPost)
		{
			Fail(FString::Printf(TEXT("screens_defence: refused (shelter %d, role %d, post %d)"), bShelter, bRole, bPost));
		}
		CameraAt(At.x, At.y, 3.0f);
	}, [=, this]()
	{
		const colony::Sim& Sim = *Bridge()->GetColonySim();
		const colony::DefensePlan* Plan = Sim.things().registry().try_get<colony::DefensePlan>(State->Gunner);
		if (!Sim.raids().state().hasShelter || !Plan || !Plan->hasSpot)
		{
			Fail(TEXT("screens_defence: the shelter or the post isn't set"));
		}
		if (Defence()->GetStats().WindowFrames == State->Frames)
		{
			Fail(TEXT("screens_defence: the Defence window was never drawn"));
		}
		Hud()->OpenScreen(EHudScreen::None);
		Hud()->CloseTabs();
	});

	// 7. The mortar: selected, manned, aimed by a pick on the map (a point too close is refused first), its circles drawn.
	AddPhase(TEXT("screens_mortar"), [=, this]()
	{
		FSimPick Gun;
		Gun.Kind = ESimPickKind::Thing;
		Gun.Thing = State->Mortar;
		Overseer()->Select(Gun);
		Defence()->SetHoldFire({State->Mortar}, true);
		if (!Defence()->Man(State->Mortar, State->Gunner))
		{
			Fail(TEXT("screens_mortar: nobody could man it: ") + Defence()->WhyNotMan(State->Mortar, State->Gunner));
			return;
		}
		for (int32 Step = 0; Step < 300 && !Bridge()->GetColonySim()->artillery().manned(State->Mortar); ++Step)
		{
			Bridge()->StepOnce();
		}
		FSimPick Ground;
		Ground.Kind = ESimPickKind::Cell;
		Ground.Cell = colony::CellPos{State->Mark.x, State->Mark.y + 30, 0};
		Defence()->BeginAim({State->Mortar});
		Defence()->HandlePick(FSimPick(), Ground);
		if (Defence()->GetPick() != EDefensePick::Aim)
		{
			Fail(TEXT("screens_mortar: a point inside its minimum range was taken"));
		}
		Ground.Cell = State->Mark;
		Defence()->HandlePick(FSimPick(), Ground);
		if (Defence()->GetPick() != EDefensePick::None)
		{
			Fail(TEXT("screens_mortar: the picked point was refused"));
		}
		State->Frames = Defence()->GetStats().GizmoFrames;
		State->Circles = Defence()->GetStats().CircleFrames;
		CameraAt(static_cast<float>(State->Mark.x), static_cast<float>(State->Mark.y) + 20.0f, 4.0f);
	}, [=, this]()
	{
		if (!Bridge()->GetColonySim()->artillery().manned(State->Mortar))
		{
			Fail(TEXT("screens_mortar: the crew never got to it"));
		}
		if (Defence()->GetStats().GizmoFrames == State->Frames || Defence()->GetStats().CircleFrames == State->Circles)
		{
			Fail(TEXT("screens_mortar: its tiles or its circles weren't drawn"));
		}
	});

	// 8. Fire at will: one shell comes down inside the circle.
	AddPhase(TEXT("screens_shell"), [=, this]()
	{
		const float Circle = Bridge()->GetColonySim()->artillery().missRadius(State->Mortar, State->Gunner);
		Defence()->SetHoldFire({State->Mortar}, false);
		colony::Event Blast;
		if (!ScreensSmokeStepUntil(*Bridge(), colony::EventType::Explosion, 900, &Blast))
		{
			Fail(TEXT("screens_shell: no shell landed"));
			return;
		}
		const float Off = std::hypot(Blast.x - (static_cast<float>(State->Mark.x) + 0.5f), Blast.y - (static_cast<float>(State->Mark.y) + 0.5f));
		Notes.Add(FString::Printf(TEXT("screens_shell: landed %.1f m from the mark (circle %.1f m)"), Off, Circle));
		State->bLanded = Off <= Circle + 0.1f;
	}, [=, this]()
	{
		if (!State->bLanded)
		{
			Fail(TEXT("screens_shell: the shell didn't land inside the circle"));
		}
		Defence()->StopManning({State->Mortar});
	});
}
