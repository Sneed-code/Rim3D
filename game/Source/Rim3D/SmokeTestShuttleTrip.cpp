// Smoke test `shuttletrip` (docs/design/outland.md step 3, part 2): a colonist gets in the colony's shuttle and flies it,
// with the colonists standing beside it, to the next world tile; it lands on that tile's map, which the game then draws.
#include "SmokeTest.h"

#include "AircraftSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <vector>

namespace
{
	const FVector ShuttleTripSmokeOrigin(-2500000.0, -900000.0, 0.0);

	struct FShuttleTripSmokeState
	{
		int32 Tile = -1;
		uint32 Shuttle = 0;
		colony::Entity Pilot = colony::kNoEntity;
		int32 Aboard = 0;
	};

	bool ShuttleTripSmokeStepUntil(colony::Sim& Sim, colony::EventType Type, int32 Limit)
	{
		for (int32 I = 0; I < Limit; ++I)
		{
			Sim.step();
			for (const colony::Event& E : Sim.events())
			{
				if (E.type == Type)
				{
					return true;
				}
			}
		}
		return false;
	}
}

void USmokeTestSubsystem::BuildShuttleTripPhases()
{
	const TSharedRef<FShuttleTripSmokeState> State = MakeShared<FShuttleTripSmokeState>();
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
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto Air = [this]() { return GetWorld()->GetSubsystem<UAircraftSubsystem>(); };
	const auto LookAt = [=](float X, float Y, float Zoom)
	{
		if (AOverseerPawn* Cam = Overseer() ? Overseer()->GetOverseerPawn() : nullptr)
		{
			Cam->ResetView();
			Cam->Zoom(Zoom);
			Cam->FocusOn(Bridge()->SimToWorld(X, Y, 0));
			Cam->SnapCamera();
		}
	};

	// 1. A colony on the world map; the shuttle is set down beside a colonist, who gets in.
	AddPhase(TEXT("shuttletrip_start"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Overseer() || !Air())
		{
			Fail(TEXT("USimSubsystem, UOverseerSubsystem or UAircraftSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		B->SetWorldOrigin(ShuttleTripSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetFollowProtagonist(false);
		Overseer()->EnterOverseerMode();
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
		std::vector<colony::Entity> Pawns;
		for (const auto [E, C] : Sim->things().registry().view<const colony::Colonist>().each())
		{
			if (!C.protagonist && Sim->things().spawned(E))
			{
				Pawns.push_back(E);
			}
		}
		std::sort(Pawns.begin(), Pawns.end());
		if (State->Tile < 0 || Pawns.empty())
		{
			Fail(TEXT("No tile next door to fly to, or no colonists"));
			return;
		}
		State->Pilot = Pawns.front();
		const colony::Position& At = Sim->things().registry().get<colony::Position>(State->Pilot);
		colony::AircraftCommand Spawn;
		Spawn.action = colony::AircraftAction::Spawn;
		Spawn.def = "Shuttle_Flyer";
		Spawn.x = At.x + 2.0f;
		Spawn.y = At.y;
		B->Submit(Spawn);
		Sim->step();
		if (Sim->aircraft().all().empty())
		{
			Fail(TEXT("The shuttle didn't spawn"));
			return;
		}
		State->Shuttle = Sim->aircraft().all().front().id;
		colony::AircraftCommand Mount;
		Mount.action = colony::AircraftAction::Mount;
		Mount.id = State->Shuttle;
		Mount.pawn = State->Pilot;
		B->Submit(Mount);
		Sim->step();
		B->StepOnce();
		LookAt(At.x + 2.0f, At.y, 2.0f);
	}, 2.5f, 1.5f, [=, this]()
	{
		const colony::Sim* Sim = Bridge()->GetColonySim();
		const colony::Aircraft* A = Sim ? Sim->aircraft().find(State->Shuttle) : nullptr;
		if (!A || A->rider != State->Pilot)
		{
			Fail(TEXT("shuttletrip_start: the colonist didn't get in the shuttle"));
			return;
		}
		if (!Air()->HasArt(State->Shuttle))
		{
			Fail(TEXT("shuttletrip_start: the shuttle has no model (assets/aircraft.json artFolder)"));
		}
	});

	// 2. Off to the next tile (the console's Sim.FlyTo path: Bridge Submit of Travel), run ahead offscreen until it
	// lands; then the game draws that tile's map, the shuttle on it.
	AddPhase(TEXT("shuttletrip_fly"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetColonySim());
		colony::AircraftCommand Travel;
		Travel.action = colony::AircraftAction::Travel;
		Travel.id = State->Shuttle;
		Travel.tile = State->Tile;
		B->Submit(Travel);
		Sim->step();
		if (Sim->shuttleTrips().empty())
		{
			Fail(TEXT("shuttletrip_fly: the trip was refused"));
			return;
		}
		State->Aboard = static_cast<int32>(Sim->shuttleTrips().front().pawns.size());
		if (!ShuttleTripSmokeStepUntil(*Sim, colony::EventType::ShuttleLanded, 12000))
		{
			Fail(TEXT("shuttletrip_fly: the shuttle never landed on the next tile"));
			return;
		}
		B->StepOnce();
		if (!B->ViewMap(State->Tile))
		{
			Fail(TEXT("shuttletrip_fly: ViewMap refused the tile"));
			return;
		}
		const colony::Sim* There = B->GetSim();
		if (There && !There->aircraft().all().empty())
		{
			const colony::Aircraft& A = There->aircraft().all().front();
			LookAt(A.x, A.y, 2.5f);
		}
	}, 3.0f, 2.0f, [=, this]()
	{
		USimSubsystem* B = Bridge();
		const colony::Sim* There = B->GetSim();
		if (!There || There == B->GetColonySim() || There->aircraft().all().empty())
		{
			Fail(TEXT("shuttletrip_fly: the tile's map has no shuttle on it"));
			return;
		}
		int32 Out = 0;
		for (const colony::Entity E : There->things().registry().view<const colony::Colonist>())
		{
			Out += There->things().spawned(E) ? 1 : 0;
		}
		Notes.Add(FString::Printf(TEXT("shuttletrip_fly: tile %d, %d aboard, %d colonists out on its map, day %lld"), State->Tile, State->Aboard,
			Out, static_cast<long long>(B->GetColonySim()->time().day() + 1)));
		if (Out < State->Aboard || !Air()->HasArt(There->aircraft().all().front().id))
		{
			Fail(TEXT("shuttletrip_fly: the colonists didn't get out, or the shuttle isn't drawn there"));
		}
	});

	// 3. Home again: the colony's map is drawn.
	AddPhase(TEXT("shuttletrip_home"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		B->ViewMap(-1);
		const colony::Map& Map = B->GetSim()->map();
		LookAt(Map.width() * 0.5f, Map.height() * 0.5f, 3.0f);
	}, 1.5f, 1.0f, [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (B->GetSim() != B->GetColonySim())
		{
			Fail(TEXT("shuttletrip_home: still drawing the other map"));
		}
		B->SetFollowProtagonist(true);
	});
}
