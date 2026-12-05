// Smoke test `othermap` (docs/design/outland.md step 3, part 1): two colonists caravan to the next tile and walk onto its
// map; the game draws that map, an order given there reaches it, and the view goes home again.
#include "SmokeTest.h"

#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Caravans.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <vector>

namespace
{
	const FVector OtherMapSmokeOrigin(-2500000.0, 900000.0, 0.0);

	struct FOtherMapSmokeState
	{
		int32 Tile = -1;
		int32 HomeGeneration = 0;
		colony::Entity Visitor = colony::kNoEntity;  // on the other map's sim
		uint64 DraftId = 0;
	};

	bool OtherMapSmokeStepUntil(colony::Sim& Sim, colony::EventType Type, int32 Limit)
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

void USmokeTestSubsystem::BuildOtherMapPhases()
{
	const TSharedRef<FOtherMapSmokeState> State = MakeShared<FOtherMapSmokeState>();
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
	const auto LookAt = [=](float X, float Y)
	{
		if (AOverseerPawn* Cam = Overseer() ? Overseer()->GetOverseerPawn() : nullptr)
		{
			Cam->ResetView();
			Cam->Zoom(3.0f);
			Cam->FocusOn(Bridge()->SimToWorld(X, Y, 0));
			Cam->SnapCamera();
		}
	};

	// 1. A colony on the world map; two colonists caravan to the next tile and walk onto its map (run ahead offscreen).
	AddPhase(TEXT("othermap_start"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !Overseer())
		{
			Fail(TEXT("USimSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.Scenario = TEXT("Crashlanded");
		Options.bWorld = true;
		B->SetWorldOrigin(OtherMapSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetFollowProtagonist(false);
		Overseer()->EnterOverseerMode();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetColonySim());
		const colony::World& World = *Sim->world();
		for (int32 D = 0; D < 8 && State->Tile < 0; ++D)
		{
			const int32 Tile = World.neighbour(World.startTile(), D);
			if (Tile >= 0 && World.canVisit(Tile) && World.tile(Tile).settlement == colony::kNoSettlement &&
				!Sim->caravans().findPath(World.startTile(), Tile, 0).empty())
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
		Pawns.resize(std::min<size_t>(Pawns.size(), 2));
		if (State->Tile < 0 || Pawns.empty())
		{
			Fail(TEXT("No tile next door to caravan to, or no colonists"));
			return;
		}
		colony::CaravanCommand Form;
		Form.action = "Form";
		Form.pawns = Pawns;
		Form.tile = State->Tile;
		Sim->submit(Form);
		if (!OtherMapSmokeStepUntil(*Sim, colony::EventType::CaravanArrived, 3 * colony::kSecondsPerDay))
		{
			Fail(TEXT("The caravan never got to the next tile"));
			return;
		}
		colony::CaravanCommand Visit;
		Visit.action = "Visit";
		Visit.caravan = Sim->caravans().caravans().front().id;
		Sim->submit(Visit);
		Sim->step();
		B->StepOnce();
		if (Sim->otherMap(State->Tile) == nullptr)
		{
			Fail(TEXT("The caravan didn't walk onto the tile's map"));
			return;
		}
		State->HomeGeneration = B->GetSimGeneration();
		Notes.Add(FString::Printf(TEXT("othermap_start: caravan on tile %d's map, day %lld"), State->Tile,
			static_cast<long long>(Sim->time().day() + 1)));
	}, 1.0f, 1.0f, [] {});

	// 2. Draw that map: the bridge's sim is the tile's, the snapshot its things.
	AddPhase(TEXT("othermap_view"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (!B || !B->ViewMap(State->Tile))
		{
			Fail(TEXT("othermap_view: ViewMap refused the tile"));
			return;
		}
		const colony::Sim* Map = B->GetSim();
		for (const auto [E, C] : Map->things().registry().view<const colony::Colonist>().each())
		{
			if (Map->things().spawned(E) && State->Visitor == colony::kNoEntity)
			{
				State->Visitor = E;
			}
		}
		if (const colony::ThingView* V = B->GetCurrentSnapshot().find(State->Visitor))
		{
			LookAt(V->x, V->y);
		}
	}, 2.5f, 2.0f, [=, this]()
	{
		USimSubsystem* B = Bridge();
		const colony::Sim* Map = B ? B->GetSim() : nullptr;
		if (!Map || Map == B->GetColonySim() || B->GetViewedTile() != State->Tile)
		{
			Fail(TEXT("othermap_view: the bridge still draws the colony's map"));
			return;
		}
		Notes.Add(FString::Printf(TEXT("othermap_view: %d m map, %d things in the snapshot, generation %d -> %d"), Map->map().width(),
			static_cast<int32>(B->GetCurrentSnapshot().things.size()), State->HomeGeneration, B->GetSimGeneration()));
		if (B->GetSimGeneration() == State->HomeGeneration || B->GetCurrentSnapshot().find(State->Visitor) == nullptr)
		{
			Fail(TEXT("othermap_view: the snapshot isn't the other map's"));
		}
	});

	// 3. An order given while looking at it reaches that map (drafted there).
	AddPhase(TEXT("othermap_order"), [=, this]()
	{
		colony::DraftCommand Draft;
		Draft.pawn = State->Visitor;
		Draft.drafted = true;
		State->DraftId = Bridge()->Submit(Draft);
	}, 1.0f, 1.0f, [=, this]()
	{
		const colony::Sim* Map = Bridge()->GetSim();
		const colony::Fighter* F = Map ? Map->things().registry().try_get<colony::Fighter>(State->Visitor) : nullptr;
		if (!F || !F->drafted)
		{
			Fail(TEXT("othermap_order: drafting a colonist on the other map didn't reach it"));
		}
	});

	// 4. Home again: the colony's map is drawn.
	AddPhase(TEXT("othermap_home"), [=, this]()
	{
		USimSubsystem* B = Bridge();
		B->ViewMap(-1);
		const colony::Map& Map = B->GetSim()->map();
		LookAt(Map.width() * 0.5f, Map.height() * 0.5f);
	}, 2.0f, 1.0f, [=, this]()
	{
		USimSubsystem* B = Bridge();
		if (B->GetSim() != B->GetColonySim() || B->GetViewedTile() != -1)
		{
			Fail(TEXT("othermap_home: still drawing the other map"));
		}
		B->SetFollowProtagonist(true);
	});
}
