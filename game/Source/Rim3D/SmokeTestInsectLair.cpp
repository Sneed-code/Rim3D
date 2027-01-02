// Smoke test `insectlair` (docs/design/insect-lair.md): the great lair is worked out and drawn whole; the overseer looks down into
// it, with the ground taken away and the pods lit; walls and combs broken in the sim go from the picture; and the ground comes
// back. All of it with the game paused, so nobody is eaten meanwhile.
#include "SmokeTest.h"

#include "InsectLairSubsystem.h"
#include "LevelsSubsystem.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/LairLife.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <cmath>

namespace
{
	const FVector InsectLairSmokeOrigin(-1400000.0, 300000.0, 0.0);

	struct FInsectLairSmokeState
	{
		colony::CellPos From;  // a floor cell with a wall that can be dug beside it
		int32 WayX = 0;
		int32 WayY = 0;
		int32 Redrawn = 0;
		int32 Broken = 0;
		bool bReady = false;
	};

	/** The floor cell nearest to the largest room's middle with three cells of wall beside it that can be dug. */
	bool InsectLairSmokeFindWall(const colony::Sim& Sim, FInsectLairSmokeState& Out)
	{
		const colony::InsectLair& Lair = Sim.map().lair();
		const colony::LairRoom* Largest = nullptr;
		for (const colony::LairRoom& Room : Lair.rooms())
		{
			if (!Largest || Room.rx * Room.ry > Largest->rx * Largest->ry)
			{
				Largest = &Room;
			}
		}
		if (!Largest)
		{
			return false;
		}
		static constexpr int32 Ways[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
		const colony::CellRect Bounds = Lair.bounds();
		double Best = 1.0e9;
		for (int32 Y = Bounds.minY + 2; Y < Bounds.minY + Bounds.sizeY - 2; ++Y)
		{
			for (int32 X = Bounds.minX + 2; X < Bounds.minX + Bounds.sizeX - 2; ++X)
			{
				const colony::CellPos Cell{X, Y, colony::Map::kDeepLevel};
				const double Far = std::hypot(X - Largest->x, Y - Largest->y);
				if (Far >= Best || !Sim.map().walkable(Cell) || Lair.pastSeam(static_cast<float>(X), static_cast<float>(Y)) < 12)
				{
					continue;
				}
				for (const int32 (&Way)[2] : Ways)
				{
					bool bWall = true;
					for (int32 I = 1; I <= 4 && bWall; ++I)
					{
						bWall = Sim.map().canDigDeep(colony::CellPos{X + Way[0] * I, Y + Way[1] * I, colony::Map::kDeepLevel});
					}
					if (bWall)
					{
						Best = Far;
						Out.From = Cell;
						Out.WayX = Way[0];
						Out.WayY = Way[1];
						break;
					}
				}
			}
		}
		return Best < 1.0e9;
	}
}

void USmokeTestSubsystem::BuildInsectLairPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FInsectLairSmokeState> State = MakeShared<FInsectLairSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [=]() { return const_cast<colony::Sim*>(Bridge()->GetSim()); };
	const auto Lair = [this]() { return GetWorld()->GetSubsystem<UInsectLairSubsystem>(); };
	const auto Levels = [this]() { return GetWorld()->GetSubsystem<ULevelsSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto AddPhase = [=, this](const TCHAR* Name, float Seconds, TFunction<void()> Setup, TFunction<void()> Check, TFunction<bool()> Ready)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.WarmupSeconds = Seconds;
		Phase.MeasureSeconds = 1.0f;
		Phase.Setup = [=]()
		{
			if (State->bReady)
			{
				Setup();
			}
		};
		Phase.Verify = [=]()
		{
			if (State->bReady)
			{
				Check();
			}
		};
		Phase.Ready = [=]() { return !State->bReady || Ready(); };
		Phases.Add(MoveTemp(Phase));
	};

	// 1. The map with the lair under it. Somebody has been down there, or the overseer couldn't look.
	FPhase Start;
	Start.Name = TEXT("insectlair_start");
	Start.WarmupSeconds = 5.0f;
	Start.MeasureSeconds = 1.0f;
	Start.Setup = [=, this]()
	{
		if (!Bridge() || !Lair() || !Levels() || !Overseer())
		{
			Fail(TEXT("insectlair_start: a subsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 384;
		Options.bInsectLair = true;
		Options.Scenario = TEXT("Crashlanded");
		Bridge()->SetWorldOrigin(InsectLairSmokeOrigin);
		if (!Bridge()->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		Bridge()->SetSpeed(0);
		colony::Sim* Sim = SimOf();
		if (!Sim->map().hasDeepLevel() || !InsectLairSmokeFindWall(*Sim, *State))
		{
			Fail(TEXT("insectlair_start: this map has no lair, or none with a wall to dig"));
			return;
		}
		const colony::Entity Visitor = Sim->things().spawn("Human", State->From);
		if (Visitor == colony::kNoEntity)
		{
			Fail(TEXT("insectlair_start: nobody can stand in the lair"));
			return;
		}
		(void)Sim->things().registry().get_or_emplace<colony::Colonist>(Visitor);
		Bridge()->StepOnce();
		if (!Sim->lair().state().entered)
		{
			Fail(TEXT("insectlair_start: the lair did not notice its visitor"));
		}
		State->bReady = true;
		Overseer()->EnterOverseerMode();
	};
	Start.Ready = [=]() { return !State->bReady || Lair()->IsBuilt(); };
	Phases.Add(MoveTemp(Start));

	// 2. All of it is up. A second phase to wait in, for a PC that is busy with other things.
	AddPhase(TEXT("insectlair_built"), 1.0f, []() {}, [=, this]()
	{
		const FInsectLairStats& Stats = Lair()->GetStats();
		if (!Lair()->IsBuilt() || Stats.Blocks < Stats.BlocksWanted || Stats.BlocksWanted == 0)
		{
			Fail(FString::Printf(TEXT("insectlair_built: %d of %d blocks of the lair are up"), Stats.Blocks, Stats.BlocksWanted));
		}
		if (Stats.KindsMissing > 0)
		{
			Fail(FString::Printf(TEXT("insectlair_built: %d kinds of its pieces have no model (the lair kit's art steps)"), Stats.KindsMissing));
		}
		if (Stats.Pieces == 0 || Stats.Pods == 0 || Stats.Triangles == 0 || Stats.GrowthTriangles == 0)
		{
			Fail(FString::Printf(TEXT("insectlair_built: %d pieces, %d pods, %lld triangles, %lld of them grown"), Stats.Pieces, Stats.Pods, Stats.Triangles, Stats.GrowthTriangles));
		}
		PhaseNumbers.Add(TEXT("lair_pieces"), Stats.Pieces);
		PhaseNumbers.Add(TEXT("lair_slowest_upload_ms"), Stats.SlowestUploadMs);
	}, [=]() { return Lair()->IsBuilt(); });

	// 3. Page Down: into it, with the ground away.
	AddPhase(TEXT("insectlair_down"), 3.0f, [=]()
	{
		Levels()->StepViewLevel(-1);
		if (AOverseerPawn* Cam = Overseer()->GetOverseerPawn())
		{
			Cam->ResetView();
			Cam->FocusOn(Bridge()->SimToWorld(State->From.x + 0.5f, State->From.y + 0.5f, colony::Map::kDeepLevel));
			Cam->SnapCamera();
		}
	}, [=, this]()
	{
		const FInsectLairStats& Stats = Lair()->GetStats();
		if (Levels()->GetViewLevel() != colony::Map::kDeepLevel || !Stats.bGroundHidden)
		{
			Fail(TEXT("insectlair_down: the overseer does not look down into the lair"));
		}
		if (Stats.LightsOn == 0)
		{
			Fail(TEXT("insectlair_down: no pod gives light"));
		}
		// With the sky's exposure switched off the lair was drawn, and black.
		const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
		PhaseNumbers.Add(TEXT("lair_exposure_ev"), Sky ? Sky->GetMeasuredExposure() : -99.0f);
		if (!Sky || !Sky->IsExposureKept())
		{
			Fail(FString::Printf(TEXT("insectlair_down: the camera's exposure is %.2f EV, not one the sky allows: the lair stands black or white"),
				Sky ? Sky->GetMeasuredExposure() : -99.0f));
		}
	}, [=, this]()
	{
		const USkySubsystem* Sky = GetWorld()->GetSubsystem<USkySubsystem>();
		return Lair()->GetStats().bGroundHidden && Lair()->GetStats().LightsOn > 0 && Sky && Sky->IsExposureKept();
	});

	// 4. Paused, a wall is marked to be mined; then the marked cells and a few combs are broken, as picks and shots do it.
	AddPhase(TEXT("insectlair_dig"), 2.0f, [=, this]()
	{
		colony::Sim* Sim = SimOf();
		const FInsectLairSmokeState& S = *State;
		colony::DesignateCommand Mark;
		Mark.area = colony::CellRect{FMath::Min(S.From.x + S.WayX, S.From.x + 3 * S.WayX), FMath::Min(S.From.y + S.WayY, S.From.y + 3 * S.WayY), 1 + 2 * FMath::Abs(S.WayX),
			1 + 2 * FMath::Abs(S.WayY), colony::Map::kDeepLevel};
		Bridge()->Submit(std::move(Mark));
		Bridge()->StepOnce();
		if (Bridge()->GetCurrentSnapshot().designations.size() != 3)
		{
			Fail(FString::Printf(TEXT("insectlair_dig: %d of 3 wall cells are marked for mining"), static_cast<int32>(Bridge()->GetCurrentSnapshot().designations.size())));
		}
		State->Redrawn = Lair()->GetStats().Redrawn;
		State->Broken = 0;
		for (int32 I = 1; I <= 3; ++I)
		{
			const colony::CellPos Cell{S.From.x + S.WayX * I, S.From.y + S.WayY * I, colony::Map::kDeepLevel};
			if (!Sim->mineables().hit(Cell, 4000) || !Sim->map().walkable(Cell))
			{
				Fail(TEXT("insectlair_dig: a wall of the lair does not break"));
			}
		}
		const auto& Props = Sim->map().lair().props();
		for (size_t I = 0; I < Props.size() && State->Broken < 3; ++I)
		{
			const auto Prop = Props[I];
			const colony::CellPos Cell{FMath::FloorToInt32(Prop.x), FMath::FloorToInt32(Prop.y), colony::Map::kDeepLevel};
			if (!Prop.gone && Prop.kind == colony::LairPropKind::Comb && Sim->mineables().has(Cell) && Sim->mineables().hit(Cell, 4000))
			{
				++State->Broken;
			}
		}
		if (State->Broken == 0)
		{
			Fail(TEXT("insectlair_dig: no comb of the lair can be broken"));
		}
		Bridge()->StepOnce();
	}, [=, this]()
	{
		const FInsectLairStats& Stats = Lair()->GetStats();
		if (Stats.Redrawn <= State->Redrawn)
		{
			Fail(TEXT("insectlair_dig: the dug wall is still in the picture"));
		}
		if (State->Broken > 0 && Stats.PiecesGone == 0)
		{
			Fail(TEXT("insectlair_dig: the broken combs are still in the picture"));
		}
		if (!Lair()->IsUpToDate())
		{
			Fail(TEXT("insectlair_dig: the picture has not caught up with the lair"));
		}
	}, [=]() { return Lair()->GetStats().Redrawn > State->Redrawn && Lair()->IsUpToDate(); });

	// 5. Page Up: the ground is back.
	AddPhase(TEXT("insectlair_up"), 1.0f, [=]() { Levels()->StepViewLevel(1); }, [=, this]()
	{
		if (Levels()->GetViewLevel() != 0 || Lair()->GetStats().bGroundHidden)
		{
			Fail(TEXT("insectlair_up: the ground did not come back"));
		}
	}, [=]() { return !Lair()->GetStats().bGroundHidden; });
}
