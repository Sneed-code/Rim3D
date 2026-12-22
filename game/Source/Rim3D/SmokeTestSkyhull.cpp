// Smoke test `skyhull` (docs/design/skyhull.md): a small flying base stands beside the colonists; it is sent to the next
// world tile, climbs away with its roofs on and its people aboard, is turned a quarter over that tile's map and comes down on it, drawn as a stand-in until the real buildings
// stand there.
#include "SmokeTest.h"

#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "SkyhullSubsystem.h"
#include "WorldScreenSubsystem.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Skyhull.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	const FVector SkyhullSmokeOrigin(-2900000.0, -900000.0, 0.0);
	constexpr int32 SkyhullSmokeWide = 16;
	constexpr int32 SkyhullSmokeLong = 14;

	struct FSkyhullSmokeState
	{
		int32 Tile = -1;
		colony::Entity Engine = colony::kNoEntity;
		colony::CellPos Corner;
		int32 Buildings = 0;
	};

	/** Steps until the first flight is in this stage; false if it never is. */
	bool SkyhullSmokeStepUntil(colony::Sim& Sim, colony::SkyhullStage Stage, int32 Limit)
	{
		for (int32 I = 0; I < Limit; ++I)
		{
			if (!Sim.skyhullFlights().empty() && Sim.skyhullFlights().front().stage == Stage)
			{
				return true;
			}
			Sim.step();
		}
		return false;
	}

	/** Deck, engine, console, a full tank, two thrusters and a walled room with a bed; the people stand on it. */
	bool SkyhullSmokeBuild(colony::Sim& Sim, FSkyhullSmokeState& State)
	{
		std::vector<colony::CellPos> Shape;
		for (int32 Y = 0; Y < SkyhullSmokeLong; ++Y)
		{
			for (int32 X = 0; X < SkyhullSmokeWide; ++X)
			{
				Shape.push_back(colony::CellPos{X, Y, 0});
			}
		}
		if (!Sim.skyhull().findLanding(Shape, Sim.map().width() / 2, Sim.map().height() / 2, State.Corner))
		{
			return false;
		}
		const auto At = [&State](int32 X, int32 Y) { return colony::CellPos{State.Corner.x + X, State.Corner.y + Y, 0}; };
		const colony::DefId Deck = Sim.defs().idOf("Terrain", "LiftDeck");
		for (const colony::CellPos& Cell : Shape)
		{
			const colony::CellPos Ground = At(Cell.x, Cell.y);
			Sim.plants().remove(Ground);
			const std::vector<colony::Entity> Lying = Sim.things().itemsAt(Ground);
			for (const colony::Entity Item : Lying)
			{
				Sim.things().destroy(Item);
			}
			if (!Sim.floors().set(Ground, Deck))
			{
				return false;
			}
		}
		State.Engine = Sim.things().spawn("LiftEngine", At(2, 5));
		const colony::Entity Tank = Sim.things().spawn("ChemfuelTankSmall", At(0, 0));
		const bool bParts = Sim.things().spawn("PilotConsole", At(2, 10)) != colony::kNoEntity &&
			Sim.things().spawn("ThrusterSmall", At(4, 0)) != colony::kNoEntity && Sim.things().spawn("ThrusterSmall", At(6, 0)) != colony::kNoEntity;
		if (State.Engine == colony::kNoEntity || Tank == colony::kNoEntity || !bParts)
		{
			return false;
		}
		Sim.things().registry().get<colony::Fuel>(Tank).amount = 250.0f;
		const colony::DefId Steel = Sim.defs().idOf("Things", "Steel");
		for (int32 Y = 5; Y <= 11; ++Y)
		{
			for (int32 X = 8; X <= 14; ++X)
			{
				if (Y > 5 && Y < 11 && X > 8 && X < 14)
				{
					continue;
				}
				const colony::Entity Wall = Sim.things().spawn(X == 8 && Y == 8 ? "Door" : "Wall", At(X, Y));
				if (Wall != colony::kNoEntity)
				{
					Sim.things().registry().emplace_or_replace<colony::BuiltOf>(Wall, colony::BuiltOf{Steel});
				}
			}
		}
		Sim.things().spawn("Bed", At(9, 9));
		int32 Index = 0;
		for (const auto [E, Who, Spot] : Sim.things().registry().view<const colony::Colonist, colony::Position>().each())
		{
			const colony::CellPos Stand = Index == 0 ? At(5, 11) : At(6 + Index % 2, 3 + Index / 2);
			Spot = colony::Position{static_cast<float>(Stand.x) + 0.5f, static_cast<float>(Stand.y) + 0.5f, 0};
			++Index;
		}
		Sim.rooms().setInstantRoofs(true);
		Sim.step();
		Sim.rooms().setInstantRoofs(false);
		return true;
	}
}

void USmokeTestSubsystem::BuildSkyhullPhases()
{
	const TSharedRef<FSkyhullSmokeState> State = MakeShared<FSkyhullSmokeState>();
	const auto AddPhase = [this](const TCHAR* Name, TFunction<void()> Setup, float Warm, float Measure, TFunction<void()> OnEnd)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = Warm;
		Phase.MeasureSeconds = Measure;
		Phase.Verify = MoveTemp(OnEnd);
		Phases.Add(MoveTemp(Phase));
	};
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Hull = [this]() { return GetWorld()->GetSubsystem<USkyhullSubsystem>(); };
	const auto LookAt = [this, Bridge](float X, float Y, float Zoom)
	{
		const UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		if (AOverseerPawn* Cam = Overseer ? Overseer->GetOverseerPawn() : nullptr)
		{
			Cam->ResetView();
			Cam->Zoom(Zoom);
			Cam->FocusOn(Bridge()->SimToWorld(X, Y, 0));
			Cam->SnapCamera();
		}
	};

	// 1. The base on the ground, and why it may fly.
	AddPhase(TEXT("skyhull_ground"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		UOverseerSubsystem* Overseer = GetWorld()->GetSubsystem<UOverseerSubsystem>();
		if (!B || !Hull() || !Overseer)
		{
			Fail(TEXT("USimSubsystem, UOverseerSubsystem or USkyhullSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 96;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		B->SetWorldOrigin(SkyhullSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		Overseer->EnterOverseerMode();
		B->SetSpeed(0);  // stepped by hand, so a slow frame changes nothing
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetColonySim());
		Sim->stepMany(5);
		const colony::World& World = *Sim->world();
		for (int32 D = 0; D < 8 && State->Tile < 0; ++D)
		{
			const int32 Tile = World.neighbour(World.startTile(), D);
			if (Tile >= 0 && World.canVisit(Tile) && World.tile(Tile).settlement == colony::kNoSettlement)
			{
				State->Tile = Tile;
			}
		}
		if (State->Tile < 0 || !SkyhullSmokeBuild(*Sim, *State))
		{
			Fail(TEXT("skyhull_ground: no tile to fly to, or the hull could not be put up"));
			return;
		}
		B->StepOnce();
		LookAt(State->Corner.x + 8.0f, State->Corner.y + 7.0f, 1.0f);
	}, 3.0f, 1.5f, [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetColonySim();
		const colony::SkyhullReport Report = Sim->skyhull().inspect(State->Engine);
		State->Buildings = Report.buildings;
		for (const std::string& Problem : Report.problems)
		{
			Fail(FString::Printf(TEXT("skyhull_ground: it can't fly: %s"), UTF8_TO_TCHAR(Problem.c_str())));
		}
	});

	// 2. The engine winds up: the same order as the world map's Fly here. Drawn for a moment, so that the people's bodies are
	// marked to go along.
	AddPhase(TEXT("skyhull_spool"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetColonySim());
		Hull()->BeginPlanning(State->Engine);
		FString Why;
		const bool bSent = Hull()->FlyTo(State->Tile, Why);
		if (UWorldScreenSubsystem* Screen = GetWorld()->GetSubsystem<UWorldScreenSubsystem>())
		{
			Screen->SetOpen(false);
		}
		if (!bSent || !SkyhullSmokeStepUntil(*Sim, colony::SkyhullStage::Spooling, 6000))
		{
			Fail(FString::Printf(TEXT("skyhull_spool: the engine never wound up %s"), *Why));
			return;
		}
		B->StepOnce();
	}, 1.0f, 0.5f, []() {});

	// Off the ground, stepped to three seconds after lift-off.
	AddPhase(TEXT("skyhull_climb"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetColonySim());
		if (!SkyhullSmokeStepUntil(*Sim, colony::SkyhullStage::Cruising, 6000))
		{
			Fail(TEXT("skyhull_climb: it never lifted off"));
			return;
		}
		Sim->stepMany(3 * colony::kStepsPerRealSecondAt1x);
		B->StepOnce();
	}, 2.0f, 1.0f, [=, this]()
	{
		const int32 Pieces = Hull()->GetPiecesDrawn();
		const float Up = Hull()->GetHeightCm();
		Notes.Add(FString::Printf(TEXT("skyhull_climb: %d pieces drawn, %.0f cm up, %d roof cells (%s), %d of %d people"), Pieces, Up,
			Hull()->GetRoofsDrawn(), Hull()->AreRoofsShown() ? TEXT("shown") : TEXT("hidden"), Hull()->GetPeopleDrawn(), Hull()->GetPeopleAboard()));
		if (Hull()->GetRoofsDrawn() < 25 || (Up > 400.0f && !Hull()->AreRoofsShown()))
		{
			Fail(TEXT("skyhull_climb: the hull flies without its roofs"));
		}
		if (Hull()->GetPeopleAboard() == 0 || Hull()->GetPeopleDrawn() < Hull()->GetPeopleAboard())
		{
			Fail(FString::Printf(TEXT("skyhull_climb: %d of the %d people aboard are drawn"), Hull()->GetPeopleDrawn(), Hull()->GetPeopleAboard()));
		}
		if (Pieces < State->Buildings || Up < 200.0f)
		{
			Fail(FString::Printf(TEXT("skyhull_climb: %d pieces of %d buildings drawn, %.0f cm up"), Pieces, State->Buildings, Up));
		}
	});

	// 3. Over the next tile: its map is shown, the hull hovering in sight.
	AddPhase(TEXT("skyhull_hover"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetColonySim());
		if (!SkyhullSmokeStepUntil(*Sim, colony::SkyhullStage::Hovering, 20000))
		{
			Fail(TEXT("skyhull_hover: it never came to the next tile"));
			return;
		}
		Sim->stepMany(9 * colony::kStepsPerRealSecondAt1x);
		colony::SkyhullCommand Turn;
		Turn.action = "turn";
		Turn.flight = Sim->skyhullFlights().front().id;
		Turn.x = 1;
		B->Submit(Turn);
		B->StepOnce();
	}, 6.0f, 1.0f, [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (B->GetViewedTile() != State->Tile || Hull()->GetPiecesDrawn() < State->Buildings)
		{
			Fail(FString::Printf(TEXT("skyhull_hover: tile %d is shown, not %d, or the hull isn't (%d pieces)"), B->GetViewedTile(), State->Tile, Hull()->GetPiecesDrawn()));
		}
		if (Hull()->GetTurnsDrawn() != 1 || Hull()->GetPeopleDrawn() < Hull()->GetPeopleAboard() || !Hull()->AreRoofsShown())
		{
			Fail(FString::Printf(TEXT("skyhull_hover: turned %d quarters (1 wanted), %d of %d people drawn, roofs %s"), Hull()->GetTurnsDrawn(),
				Hull()->GetPeopleDrawn(), Hull()->GetPeopleAboard(), Hull()->AreRoofsShown() ? TEXT("shown") : TEXT("hidden")));
		}
	});

	// 4. Down: the real buildings stand there, the stand-in is gone, the people are out.
	AddPhase(TEXT("skyhull_down"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetColonySim());
		if (Sim->skyhullFlights().empty())
		{
			Fail(TEXT("skyhull_down: there is no flight to land"));
			return;
		}
		colony::SkyhullCommand Land;
		Land.action = "land";
		Land.flight = Sim->skyhullFlights().front().id;
		B->Submit(Land);
		for (int32 I = 0; I < 3000 && (I == 0 || !Sim->skyhullFlights().empty()); ++I)
		{
			B->StepOnce();  // through the bridge, so the touchdown's event is heard
		}
	}, 3.0f, 1.5f, [=, this]()
	{
		const colony::Sim* There = Bridge()->GetSim();
		int32 Out = 0;
		for (const colony::Entity E : There->things().registry().view<const colony::Colonist>())
		{
			Out += There->things().spawned(E) ? 1 : 0;
		}
		const bool bHull = !There->skyhull().hulls().empty();
		Notes.Add(FString::Printf(TEXT("skyhull_down: %d touchdowns, %d people out"), Hull()->GetTouchdowns(), Out));
		if (There == Bridge()->GetColonySim() || !bHull || Out == 0 || Hull()->GetTouchdowns() != 1 || Hull()->GetPiecesDrawn() != 0)
		{
			Fail(TEXT("skyhull_down: the hull or its people aren't standing on the new map, or the stand-in is still drawn"));
		}
	});
}
