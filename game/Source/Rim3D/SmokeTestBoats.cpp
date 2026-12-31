// Smoke test `boats` (docs/design/boats.md, fishing.md): a lake with one boat of each kind. The boat panel's buttons are pressed
// while the game is paused, one boat sails off by itself, then the player fishes from the bank and lets a boat's net out. What is
// waited for is counted in sim steps, never in frames or seconds.
#include "SmokeTest.h"

#include "AircraftSubsystem.h"
#include "BoatSubsystem.h"
#include "ColonyHudStyle.h"
#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "ProtagonistPawn.h"
#include "ProtagonistSubsystem.h"
#include "SimPicking.h"
#include "SimSubsystem.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Boats.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Map.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <string>

namespace
{
	const FVector BoatsSmokeOrigin(-1240000.0, 300000.0, 0.0);
	constexpr float BoatsSmokeBankX = 51.8f;  // on land, the lake to the west
	constexpr float BoatsSmokeBankY = 64.5f;
	constexpr float BoatsSmokeGoalX = 44.0f;  // where the dugout is sent
	constexpr float BoatsSmokeGoalY = 84.0f;

	struct FBoatsSmokeState
	{
		uint32 Craft[3] = {0, 0, 0};  // dugout, fishing boat, cargo boat
		int32 Frames = 0;
		int32 Fish = 0;
		FVector2D From = FVector2D::ZeroVector;
		bool bReady = false;          // the scene stands: the phases after the first need it
		bool bBite = false;
	};

	int32 BoatsSmokeAboard(const colony::Sim& Sim, uint32 Craft)
	{
		int32 Count = 0;
		if (const colony::BoatState* Boat = Sim.boats().find(Craft))
		{
			for (const auto& [Item, Held] : Boat->hold)
			{
				Count += Held;
			}
		}
		return Count;
	}

	/** Fish lying about on the map (they lie in heaps). */
	int32 BoatsSmokeAshore(const colony::Sim& Sim)
	{
		int32 Count = 0;
		for (const auto [Entity, Thing] : Sim.things().registry().view<const colony::Thing>().each())
		{
			if (Sim.things().spawned(Entity) && Sim.defs().get(Thing.def).has("fish"))
			{
				const colony::StackCount* Heap = Sim.things().registry().try_get<colony::StackCount>(Entity);
				Count += Heap ? Heap->count : 1;
			}
		}
		return Count;
	}
}

void USmokeTestSubsystem::BuildBoatsPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FBoatsSmokeState> State = MakeShared<FBoatsSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto SimOf = [=]() { return const_cast<colony::Sim*>(Bridge()->GetSim()); };
	const auto Boats = [this]() { return GetWorld()->GetSubsystem<UBoatSubsystem>(); };
	const auto Drawn = [this]() { return GetWorld()->GetSubsystem<UAircraftSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto Prot = [this]() { return GetWorld()->GetSubsystem<UProtagonistSubsystem>(); };
	const auto AddPhase = [=, this](const TCHAR* Name, TFunction<void()> Setup, TFunction<void()> Check, TFunction<bool()> Ready = nullptr)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.WarmupSeconds = 1.0f;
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
		if (Ready)
		{
			Phase.Ready = [=]() { return !State->bReady || Ready(); };
		}
		Phases.Add(MoveTemp(Phase));
	};
	/** A click on the map at sim metres, as the overseer's mouse makes it. */
	const auto Click = [=](float X, float Y) -> bool
	{
		FSimPick Pick;
		Pick.Kind = ESimPickKind::Cell;
		Pick.Cell = colony::CellPos{FMath::FloorToInt32(X), FMath::FloorToInt32(Y), 0};
		Pick.Location = Bridge()->GetWorldOrigin() + FVector(X * 100.0, Y * 100.0, 0.0);
		return Boats()->HandleClick(Pick);
	};
	/** One button of the boat panel, pressed with the game paused; `Check` looks at the sim once the panel has drawn it. */
	const auto Press = [=, this](const TCHAR* Name, const TCHAR* Label, TFunction<void()> Before, TFunction<void()> Check)
	{
		AddPhase(Name, [=]()
		{
			Bridge()->SetSpeed(0);
			Before();
			ColonyHud::PressForTest() = Label;
		}, [=, this]()
		{
			if (!ColonyHud::PressForTest().IsEmpty())
			{
				ColonyHud::PressForTest().Reset();
				Fail(FString::Printf(TEXT("%s: the boat panel has no button '%s' that can be pressed"), Name, Label));
				return;
			}
			Check();
		}, []() { return ColonyHud::PressForTest().IsEmpty(); });
	};

	// 1. The lake with its three boats, a rower in the dugout.
	FPhase Fleet;
	Fleet.Name = TEXT("boats_fleet");
	Fleet.WarmupSeconds = 6.0f;
	Fleet.MeasureSeconds = 2.0f;
	Fleet.Setup = [=, this]()
	{
		if (!Bridge() || !Boats() || !Drawn() || !Overseer() || !Prot())
		{
			Fail(TEXT("boats_fleet: a subsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		Bridge()->SetWorldOrigin(BoatsSmokeOrigin);
		if (!Bridge()->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		Bridge()->SetSpeed(0);
		colony::Sim* Sim = SimOf();
		// Deep water, x 8 to 48 and y 30 to 98, in a rim of shallows two metres wide.
		for (int32 Y = 28; Y <= 100; ++Y)
		{
			for (int32 X = 6; X <= 50; ++X)
			{
				const bool bDeep = X >= 8 && X <= 48 && Y >= 30 && Y <= 98;
				Sim->editMap().setTerrain(colony::CellPos{X, Y, 0}, bDeep ? colony::Terrain::Water : colony::Terrain::ShallowWater);
			}
		}
		Sim->fishing().fill();
		static const char* const Kinds[3] = {"Boat_Dugout", "Boat_Fishing", "Boat_Cargo"};
		static constexpr float At[3][2] = {{47.5f, 52.0f}, {40.0f, 64.0f}, {34.0f, 80.0f}};
		for (int32 I = 0; I < 3; ++I)
		{
			uint32_t Id = 0;
			std::string Error;
			if (!Sim->aircraft().launch(Sim->defs().idOf("Things", Kinds[I]), At[I][0], At[I][1], 1.5708f, 1, Id, Error))
			{
				Fail(FString::Printf(TEXT("boats_fleet: %s can't be launched: %s"), UTF8_TO_TCHAR(Kinds[I]), UTF8_TO_TCHAR(Error.c_str())));
				return;
			}
			State->Craft[I] = Id;
		}
		TArray<colony::Entity> People;
		for (const auto [Pawn, Colonist] : Sim->things().registry().view<const colony::Colonist>().each())
		{
			if (!Colonist.protagonist && Sim->things().spawned(Pawn))
			{
				People.Add(Pawn);
			}
		}
		People.Sort();
		Bridge()->StepOnce();
		std::string Error;
		if (People.IsEmpty() || !Sim->riding().mountCraft(People[0], State->Craft[0], 255, false, Error))
		{
			Fail(FString::Printf(TEXT("boats_fleet: nobody can take the dugout: %s"), UTF8_TO_TCHAR(Error.c_str())));
			return;
		}
		Sim->boats().load(State->Craft[0], Sim->defs().idOf("Things", "Steel"), 25);
		Bridge()->StepOnce();
		State->bReady = true;
		const FVector Middle = Bridge()->SimToWorld(41.0f, 66.0f, 0);
		const FVector Eye = Middle + FVector(1900.0, -2100.0, 1100.0);
		ViewFrom(Eye, (Middle - Eye).Rotation());
	};
	Fleet.Verify = [=, this]()
	{
		if (!State->bReady)
		{
			return;
		}
		const colony::Snapshot& Snapshot = Bridge()->GetCurrentSnapshot();
		if (Snapshot.waters.boats.size() != 3)
		{
			Fail(FString::Printf(TEXT("boats_fleet: the sim shows %d boats, not 3"), static_cast<int32>(Snapshot.waters.boats.size())));
		}
		for (const colony::AircraftView& Craft : Snapshot.aircraft)
		{
			FVector At;
			const FVector Wanted = Bridge()->GetWorldOrigin() + FVector(Craft.x * 100.0, Craft.y * 100.0, Craft.z * 100.0);
			if (!Drawn()->GetLocation(Craft.id, At))
			{
				Fail(FString::Printf(TEXT("boats_fleet: boat %u is not drawn"), Craft.id));
			}
			else if (FVector::Dist2D(At, Wanted) > 150.0)
			{
				Fail(FString::Printf(TEXT("boats_fleet: boat %u is drawn %.1f m from where it lies"), Craft.id, FVector::Dist2D(At, Wanted) / 100.0));
			}
			if (!Drawn()->HasArt(Craft.id))
			{
				Fail(FString::Printf(TEXT("boats_fleet: %s has no model (the codex-models and codex-art steps)"), UTF8_TO_TCHAR(Bridge()->GetSim()->defs().get(Craft.def).defName().c_str())));
			}
		}
	};
	Phases.Add(MoveTemp(Fleet));

	// 2. A click on the dugout opens its panel. All of it with the game paused.
	AddPhase(TEXT("boats_panel"), [=, this]()
	{
		Overseer()->EnterOverseerMode();
		if (AOverseerPawn* Cam = Overseer()->GetOverseerPawn())
		{
			Cam->ResetView();
			Cam->FocusOn(Bridge()->SimToWorld(47.5f, 56.0f, 0));
			Cam->SnapCamera();
		}
		State->Frames = Boats()->GetPanelFrames();
		const colony::Aircraft* Dugout = Bridge()->GetSim()->aircraft().find(State->Craft[0]);
		if (!Dugout || !Click(Dugout->x, Dugout->y))
		{
			Fail(TEXT("boats_panel: a click on the dugout doesn't pick it"));
		}
	}, [=, this]()
	{
		if (Boats()->GetPanelFrames() == State->Frames)
		{
			Fail(TEXT("boats_panel: the boat panel was not drawn"));
		}
	}, [=]() { return Boats()->GetPanelFrames() > State->Frames; });

	Press(TEXT("boats_unload"), TEXT("Unload"), []() {}, [=, this]()
	{
		// The goods go ashore piece by piece in the sim's steps, and none come by themselves while it is paused.
		for (int32 Step = 0; Step < 600 && BoatsSmokeAboard(*Bridge()->GetSim(), State->Craft[0]) != 0; ++Step)
		{
			Bridge()->StepOnce();
		}
		if (const int32 Left = BoatsSmokeAboard(*Bridge()->GetSim(), State->Craft[0]); Left != 0)
		{
			Fail(FString::Printf(TEXT("boats_unload: %d things are still in the hold"), Left));
		}
	});
	const auto CheckTask = [=, this](const TCHAR* Name, colony::BoatTask Wanted)
	{
		const colony::BoatState* Boat = Bridge()->GetSim()->boats().find(State->Craft[0]);
		if (!Boat || Boat->task != Wanted)
		{
			Fail(FString::Printf(TEXT("%s: the dugout's task is '%s', not '%s'"), Name, UTF8_TO_TCHAR(Boat ? colony::boatTaskName(Boat->task) : "no boat"),
				UTF8_TO_TCHAR(colony::boatTaskName(Wanted))));
		}
	};
	const auto CheckSail = [=, this]()
	{
		if (!Click(BoatsSmokeGoalX, BoatsSmokeGoalY))
		{
			Fail(TEXT("boats: a click on the water after Sail to is not taken for the goal"));
		}
		Bridge()->StepOnce();
	};
	Press(TEXT("boats_sail_to"), TEXT("Sail to"), []() {}, CheckSail);
	Press(TEXT("boats_stop"), TEXT("Stop"), [=]() { CheckTask(TEXT("boats_stop"), colony::BoatTask::SailTo); },
		[=]() { CheckTask(TEXT("boats_stop"), colony::BoatTask::None); });
	Press(TEXT("boats_sail_again"), TEXT("Sail to"), []() {}, CheckSail);

	// 3. Off it goes: over the water, with spray at the bow, the hull drawn where the sim has it.
	AddPhase(TEXT("boats_sail"), [=]()
	{
		const colony::Aircraft* Dugout = Bridge()->GetSim()->aircraft().find(State->Craft[0]);
		State->From = Dugout ? FVector2D(Dugout->x, Dugout->y) : FVector2D::ZeroVector;
		State->Frames = 0;
		Bridge()->SetSpeed(1);
	}, [=, this]()
	{
		const colony::Aircraft* Dugout = Bridge()->GetSim()->aircraft().find(State->Craft[0]);
		const double Gone = Dugout ? FVector2D::Distance(State->From, FVector2D(Dugout->x, Dugout->y)) : 0.0;
		if (Gone < 8.0)
		{
			Fail(FString::Printf(TEXT("boats_sail: the dugout got %.1f m on its way of 32"), Gone));
		}
		if (State->Frames == 0)
		{
			Fail(TEXT("boats_sail: no spray was drawn at its bow"));
		}
		FVector At;
		if (!Dugout || !Drawn()->GetLocation(State->Craft[0], At) || FVector::Dist2D(At, Bridge()->GetWorldOrigin() + FVector(Dugout->x * 100.0, Dugout->y * 100.0, 0.0)) > 300.0)
		{
			Fail(TEXT("boats_sail: the hull is not drawn where the dugout is"));
		}
		PhaseNumbers.Add(TEXT("boat_metres"), Gone);
	}, [=]()
	{
		const colony::Aircraft* Dugout = Bridge()->GetSim()->aircraft().find(State->Craft[0]);
		return !Dugout || (FVector2D::Distance(State->From, FVector2D(Dugout->x, Dugout->y)) >= 8.0 && State->Frames > 0);
	});
	Phases.Last().OnFrame = [=]() { State->Frames = State->bReady ? FMath::Max(State->Frames, Boats()->GetSprayDrawn()) : 0; };

	// 4. The player at the bank casts, and pulls when the float goes under.
	AddPhase(TEXT("boats_cast"), [=, this]()
	{
		colony::Sim* Sim = SimOf();
		Bridge()->SetSpeed(0);
		const colony::Entity Me = Prot()->FindProtagonist();
		if (Me == colony::kNoEntity)
		{
			Fail(TEXT("boats_cast: there is no main character"));
			return;
		}
		colony::Position& At = Sim->things().registry().get<colony::Position>(Me);
		At.x = BoatsSmokeBankX;
		At.y = BoatsSmokeBankY;
		Bridge()->StepOnce();
		if (!Prot()->EnterDirectMode(Me))
		{
			Fail(TEXT("boats_cast: the main character can't be taken in hand"));
			return;
		}
		Bridge()->StepOnce();
		if (AProtagonistPawn* Body = Prot()->GetBody())
		{
			// West, over the water. The body keeps its own look and never asks the controller's rotation.
			Body->Look(FRotator::NormalizeAxis(180.0f - Body->GetYaw()), -12.0f - Body->GetPitch());
			Body->SnapCamera();
		}
		State->Fish = BoatsSmokeAshore(*Sim);
	}, [=, this]()
	{
		// Paused all the while: the line has to go out at the press all the same.
		if (!Boats()->CastOrPull())
		{
			Fail(TEXT("boats_cast: F does not cast a line at the water's edge"));
			return;
		}
		Bridge()->StepOnce();
		if (!Bridge()->GetSim()->fishing().line(Prot()->GetControlled()) || Bridge()->GetCurrentSnapshot().waters.lines.empty())
		{
			Fail(TEXT("boats_cast: the line is not in the water"));
		}
	});
	AddPhase(TEXT("boats_bite"), [=]()
	{
		// Straight on to the bite: it can take minutes.
		const auto Bites = [=]()
		{
			for (const colony::FishingLineView& Line : Bridge()->GetCurrentSnapshot().waters.lines)
			{
				if (Line.bite)
				{
					return true;
				}
			}
			return false;
		};
		for (int32 Step = 0; Step < 4000 && !Bites(); ++Step)
		{
			Bridge()->StepOnce();
		}
		State->bBite = Bites();
	}, [=, this]()
	{
		if (!State->bBite)
		{
			Fail(TEXT("boats_bite: nothing bit in 4000 seconds"));
			return;
		}
		if (!Boats()->CastOrPull())
		{
			Fail(TEXT("boats_bite: F does not pull"));
			return;
		}
		Bridge()->StepOnce();
		if (BoatsSmokeAshore(*Bridge()->GetSim()) <= State->Fish)
		{
			Fail(TEXT("boats_bite: pulled at the bite, and no fish on the bank"));
		}
	});

	// 5. At the helm of the fishing boat the same key lets the net out.
	AddPhase(TEXT("boats_net"), [=, this]()
	{
		colony::Sim* Sim = SimOf();
		std::string Error;
		if (!Sim->riding().mountCraft(Prot()->GetControlled(), State->Craft[1], 255, false, Error))
		{
			Fail(FString::Printf(TEXT("boats_net: the main character can't take the helm: %s"), UTF8_TO_TCHAR(Error.c_str())));
			return;
		}
		Bridge()->StepOnce();
		if (!Boats()->CastOrPull())
		{
			Fail(TEXT("boats_net: F at the helm does nothing"));
			return;
		}
		Bridge()->StepOnce();
		if (const colony::BoatState* Boat = Sim->boats().find(State->Craft[1]); !Boat || Boat->task != colony::BoatTask::Fishing)
		{
			Fail(TEXT("boats_net: the net did not go out"));
		}
		Bridge()->SetSpeed(1);
	}, [=, this]()
	{
		// Fishing goes on while the boat drifts and is drawn; the same key hauls the net in again.
		if (!Boats()->CastOrPull())
		{
			Fail(TEXT("boats_net: F with the net out does nothing"));
			return;
		}
		Bridge()->StepOnce();
		if (const colony::BoatState* Boat = Bridge()->GetSim()->boats().find(State->Craft[1]); !Boat || Boat->task != colony::BoatTask::None)
		{
			Fail(TEXT("boats_net: the net did not come in"));
		}
	});
}
