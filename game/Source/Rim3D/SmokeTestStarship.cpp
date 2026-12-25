// Smoke test `starship` (docs/design/starship.md): the colony's own starship standing in its dock as a bare frame, half built and
// whole, then flown off its legs by hand with the pilot's guns firing. Frame times are written down, not judged.
#include "SmokeTest.h"

#include "ImperialDeckSubsystem.h"
#include "SimSubsystem.h"
#include "SkySubsystem.h"
#include "StarshipSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

#include "ColonySim/Aircraft.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/ShipGuns.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Starship.h"
#include "ColonySim/Things.h"

namespace
{
	const FVector StarshipSmokeOrigin(-1260000.0, 0.0, 0.0);
	constexpr int32 StarshipSmokeSize = 256;
	constexpr int32 StarshipSmokeX = 92;  // the dock's corner: 9 x 4 slabs of 8 m
	constexpr int32 StarshipSmokeY = 112;

	struct FStarshipSmokeState
	{
		colony::Entity Crane = colony::kNoEntity;
		colony::Entity Pilot = colony::kNoEntity;
		float MaxUp = 0.0f;
	};

	struct FStarshipSmokeStage
	{
		const TCHAR* Name;
		TArray<const char*> Recipes;
	};

	/** The preview pictures' own places in the ship's inside (tools/starship/deck_plan.py VIEWS), in the deck map's metres. */
	struct FStarshipSmokeView
	{
		const TCHAR* Name;
		FVector Eye;
		FVector At;
		float Fov;
	};
}

void USmokeTestSubsystem::BuildStarshipPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const TSharedRef<FStarshipSmokeState> State = MakeShared<FStarshipSmokeState>();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Ship = [this]() { return GetWorld()->GetSubsystem<UStarshipSubsystem>(); };
	const auto Edit = [=]() { return const_cast<colony::Sim*>(Bridge()->GetSim()); };
	// From a place round the middle of the dock (metres; the bow points along +X), looking at the ship.
	const auto Look = [=, this](const FVector& From, const FVector& To, float Fov)
	{
		const FVector Middle = Bridge()->SimToWorld(StarshipSmokeX + 36.0f, StarshipSmokeY + 16.0f, 0);
		const FVector Eye = Middle + From * 100.0;
		ViewFrom(Eye, (Middle + To * 100.0 - Eye).Rotation());
		Camera->GetCameraComponent()->SetFieldOfView(Fov);
	};
	const auto Craft = [=]() -> const colony::AircraftView*
	{
		const colony::Snapshot& Now = Bridge()->GetCurrentSnapshot();
		for (const colony::AircraftView& V : Now.aircraft)
		{
			if (UStarshipSubsystem::IsStarship(*Bridge(), V))
			{
				return &V;
			}
		}
		return nullptr;
	};

	FPhase Setup;
	Setup.Name = TEXT("starship_setup");
	Setup.WarmupSeconds = 3.0f;
	Setup.MeasureSeconds = 0.5f;
	Setup.Setup = [=, this]()
	{
		if (!Bridge() || !Ship())
		{
			Fail(TEXT("USimSubsystem or UStarshipSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = StarshipSmokeSize;
		Options.bFlatMap = true;
		Bridge()->SetWorldOrigin(StarshipSmokeOrigin);
		if (!Bridge()->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		Bridge()->SetSpeed(0);
		if (USkySubsystem* const Sky = GetWorld()->GetSubsystem<USkySubsystem>())
		{
			Sky->SetHourOverride(15.0f);
		}
		colony::Sim* const Sim = Edit();
		for (int32 Y = StarshipSmokeY - 40; Y < StarshipSmokeY + 72; ++Y)
		{
			for (int32 X = StarshipSmokeX - 40; X < StarshipSmokeX + 112; ++X)
			{
				Sim->plants().remove(colony::CellPos{X, Y, 0});
			}
		}
		for (int32 X = 0; X < 9; ++X)
		{
			for (int32 Y = 0; Y < 4; ++Y)
			{
				Sim->things().spawn("StarshipDockSlab", colony::CellPos{StarshipSmokeX + X * 8, StarshipSmokeY + Y * 8, 0});
			}
		}
		State->Crane = Sim->things().spawn("StarshipCrane", colony::CellPos{StarshipSmokeX + 30, StarshipSmokeY - 6, 0});
		Bridge()->StepOnce();
		Bridge()->StepOnce();
		Look(FVector(52.0, -46.0, 5.0), FVector(0.0, 0.0, 6.0), 55.0f);
	};
	Phases.Add(MoveTemp(Setup));

	static const FStarshipSmokeStage Stages[] = {
		{TEXT("frame"), {"Starship_Frame"}},
		{TEXT("half"), {"Starship_Reactor", "Starship_Engines"}},
		{TEXT("whole"), {"Starship_Plating", "Starship_Inside", "Starship_Computer", "Starship_Drive"}},
	};
	for (const FStarshipSmokeStage& Each : Stages)
	{
		FPhase Phase;
		Phase.Name = FString::Printf(TEXT("starship_%s"), Each.Name);
		Phase.WarmupSeconds = 5.0f;
		Phase.MeasureSeconds = 3.0f;
		Phase.Setup = [=, this]()
		{
			colony::Sim* const Sim = Edit();
			for (const char* Name : Each.Recipes)
			{
				const colony::Recipe* const Recipe = Sim->jobs().bills().recipe(Sim->defs().idOf("Recipes", Name));
				std::string Why;
				int32 Loads = 0;
				while (Recipe && Loads < 100 && Sim->starship().finish(State->Crane, *Recipe, Why))
				{
					++Loads;
				}
				if (Loads == 0)
				{
					Fail(FString::Printf(TEXT("starship_%s: no load of %s went in: %s"), Each.Name, UTF8_TO_TCHAR(Name), UTF8_TO_TCHAR(Why.c_str())));
				}
			}
			Bridge()->StepOnce();
			Bridge()->StepOnce();
		};
		Phase.Verify = [=, this]()
		{
			const FStarshipStats& S = Ship()->GetStats();
			PhaseNumbers.Add(TEXT("pieces"), S.Pieces);
			PhaseNumbers.Add(TEXT("shown"), S.Shown);
			if (S.Missing.Num() > 0)
			{
				Fail(FString::Printf(TEXT("starship_%s: %d models are missing (art step starship-art): %s"), Each.Name, S.Missing.Num(), *FString::Join(S.Missing, TEXT(", "))));
			}
			if (S.Shown == 0)
			{
				Fail(FString::Printf(TEXT("starship_%s: nothing of the ship is drawn"), Each.Name));
			}
		};
		Phases.Add(MoveTemp(Phase));
	}

	FPhase Close;
	Close.Name = TEXT("starship_close");
	Close.WarmupSeconds = 4.0f;
	Close.MeasureSeconds = 3.0f;
	Close.Setup = [=]() { Look(FVector(33.0, -21.0, 1.7), FVector(12.0, -2.0, 6.0), 64.0f); };
	Phases.Add(MoveTemp(Close));

	// Landed: the bridge windows show the map it stands on, from the picture taken when one goes aboard.
	FPhase Landed;
	Landed.Name = TEXT("starship_window_ground");
	Landed.WarmupSeconds = 5.0f;
	Landed.MeasureSeconds = 3.0f;
	Landed.Setup = [=, this]()
	{
		UImperialDeckSubsystem* const Deck = GetWorld()->GetSubsystem<UImperialDeckSubsystem>();
		const FVector Origin = StarshipSmokeOrigin + FVector(0.0, 0.0, 90000.0);
		if (!Deck || !Deck->TakeOutside())
		{
			Fail(TEXT("starship_window_ground: no picture was taken from the bridge"));
			return;
		}
		if (!Deck->Show(TEXT("starship_deck"), Origin, 2))
		{
			Fail(TEXT("starship_window_ground: the inside did not load"));
			return;
		}
		Deck->ShowOutside(EStarshipOutside::Ground);
		const FVector Eye = Origin + FVector(4830.0, 2130.0, 630.0);
		ViewFrom(Eye, FRotator(-4.0, -90.0, 0.0));
		Camera->GetCameraComponent()->SetFieldOfView(84.0f);
	};
	Landed.Verify = [this]()
	{
		UImperialDeckSubsystem* const Deck = GetWorld()->GetSubsystem<UImperialDeckSubsystem>();
		if (!Deck)
		{
			return;
		}
		if (Deck->GetOutside() != EStarshipOutside::Ground)
		{
			Fail(TEXT("starship_window_ground: the windows show something else"));
		}
		Deck->Hide();  // the ship flies next, and its inside would hang over it
	};
	Phases.Add(MoveTemp(Landed));

	FPhase Fly;
	Fly.Name = TEXT("starship_fly");
	Fly.WarmupSeconds = 45.0f;
	Fly.MeasureSeconds = 5.0f;
	Fly.Setup = [=, this]()
	{
		colony::Sim* const Sim = Edit();
		Sim->starship().state().stage = colony::StarshipStage::Ready;
		Sim->starship().state().fuel = 3000.0f;
		State->Pilot = Sim->things().spawn("Human", colony::CellPos{StarshipSmokeX + 1, StarshipSmokeY + 16, 0});
		Sim->things().registry().emplace<colony::Colonist>(State->Pilot);
		Sim->jobs().addWorker(State->Pilot);
		Bridge()->Submit(colony::ControlPawnCommand{State->Pilot});
		Bridge()->StepOnce();
		colony::AircraftCommand Mount;
		Mount.action = colony::AircraftAction::Mount;
		Mount.id = Sim->starship().state().craft;
		Mount.pawn = State->Pilot;
		Bridge()->Submit(Mount);
		Bridge()->SetSpeed(1);
		Look(FVector(95.0, -80.0, 12.0), FVector(0.0, 0.0, 22.0), 62.0f);
	};
	Fly.OnFrame = [=]()
	{
		const colony::AircraftView* const V = Craft();
		if (!V)
		{
			return;
		}
		const float Up = V->z - V->ground;
		State->MaxUp = FMath::Max(State->MaxUp, Up);
		colony::PilotCommand Pilot;
		Pilot.pawn = State->Pilot;
		Pilot.up = Up < 25.0f ? 1.0f : 0.0f;
		Pilot.hasAim = true;
		Pilot.aimX = V->x + 120.0f;
		Pilot.aimY = V->y - 20.0f;
		Pilot.aimZ = V->ground;
		Pilot.fire = Up > 8.0f;
		Bridge()->Submit(Pilot);
	};
	Fly.Verify = [=, this]()
	{
		const FStarshipStats& S = Ship()->GetStats();
		PhaseNumbers.Add(TEXT("shots"), S.Shots);
		PhaseNumbers.Add(TEXT("worstTipM"), S.WorstTipM);
		PhaseNumbers.Add(TEXT("maxUpM"), State->MaxUp);
		if (State->MaxUp < 5.0f)
		{
			Fail(FString::Printf(TEXT("starship_fly: it only rose %.1f m"), State->MaxUp));
		}
		if (S.Shots == 0)
		{
			Fail(TEXT("starship_fly: no gun fired"));
		}
		if (S.WorstTipM > 0.5)
		{
			Fail(FString::Printf(TEXT("starship_fly: a shell left %.1f m from the drawn end of its barrel"), S.WorstTipM));
		}
	};
	Phases.Add(MoveTemp(Fly));

	// One gun, one engine and one mast: what is shot off is gone from the hull, and falls.
	FPhase Break;
	Break.Name = TEXT("starship_break");
	Break.WarmupSeconds = 6.0f;
	Break.MeasureSeconds = 3.0f;
	Break.Setup = [=, this]()
	{
		const colony::ShipBattery& Battery = Edit()->starship().battery();
		TSet<FString> Kinds;
		for (int32 Part = 0; Part < static_cast<int32>(Battery.partCount()); ++Part)
		{
			const FString Kind = Battery.part(Part).gun ? FString(TEXT("gun")) : FString(UTF8_TO_TCHAR(Battery.part(Part).piece.c_str()));
			if (!Kinds.Contains(Kind))
			{
				Kinds.Add(Kind);
				colony::StarshipCommand Order;
				Order.action = "BreakPart";
				Order.tile = Part;
				Bridge()->Submit(Order);
			}
		}
	};
	Break.Verify = [=, this]()
	{
		const FStarshipStats& S = Ship()->GetStats();
		PhaseNumbers.Add(TEXT("partsOff"), S.PartsOff);
		PhaseNumbers.Add(TEXT("partsLain"), S.PartsLain);
		if (S.PartsOff < 3)
		{
			Fail(FString::Printf(TEXT("starship_break: %d parts are off, want a gun, an engine and a mast"), S.PartsOff));
		}
	};
	Phases.Add(MoveTemp(Break));

	// The rooms by themselves, up in the air over the map.
	static const FStarshipSmokeView Rooms[] = {
		{TEXT("hold"), {49.70, 77.00, 1.75}, {47.30, 67.00, 1.70}, 76.0f},
		{TEXT("reactor"), {45.50, 64.50, 1.75}, {49.90, 57.20, 2.00}, 82.0f},
		{TEXT("stairs"), {48.00, 53.60, 1.70}, {48.60, 48.40, 2.90}, 70.0f},
		{TEXT("passage"), {47.80, 46.40, 5.10}, {48.90, 34.00, 4.70}, 72.0f},
		{TEXT("cryo"), {44.40, 46.30, 5.10}, {43.60, 38.00, 4.50}, 74.0f},
		{TEXT("quarters"), {52.10, 45.60, 5.10}, {53.40, 40.00, 4.40}, 78.0f},
		{TEXT("galley"), {45.40, 28.90, 5.10}, {43.40, 32.80, 4.40}, 78.0f},
		{TEXT("medbay"), {51.45, 29.10, 5.10}, {53.70, 33.60, 4.35}, 78.0f},
		{TEXT("bridge"), {47.00, 24.60, 6.45}, {48.90, 18.60, 5.85}, 80.0f},
		{TEXT("mind"), {50.30, 20.60, 6.25}, {48.20, 23.40, 5.75}, 66.0f},
		{TEXT("controls"), {48.30, 21.30, 6.30}, {48.70, 17.00, 5.85}, 84.0f},
	};
	for (const FStarshipSmokeView& View : Rooms)
	{
		FPhase Phase;
		Phase.Name = FString::Printf(TEXT("starship_in_%s"), View.Name);
		Phase.WarmupSeconds = 4.0f;
		Phase.MeasureSeconds = 3.0f;
		Phase.Setup = [=, this]()
		{
			UImperialDeckSubsystem* const Deck = GetWorld()->GetSubsystem<UImperialDeckSubsystem>();
			const FVector Origin = StarshipSmokeOrigin + FVector(0.0, 0.0, 90000.0);
			Bridge()->SetSpeed(0);
			if (!Deck || (!Deck->IsShown() && !Deck->Show(TEXT("starship_deck"), Origin, 2)))
			{
				Fail(FString::Printf(TEXT("starship_in_%s: the inside did not load"), View.Name));
				return;
			}
			const FVector Eye = Origin + View.Eye * 100.0;
			ViewFrom(Eye, (Origin + View.At * 100.0 - Eye).Rotation());
			Camera->GetCameraComponent()->SetFieldOfView(View.Fov);
		};
		Phase.Verify = [=, this]()
		{
			const FImperialDeckStats& S = GetWorld()->GetSubsystem<UImperialDeckSubsystem>()->GetStats();
			PhaseNumbers.Add(TEXT("lamps"), S.Lamps);
			if (S.Missing.Num() > 0)
			{
				Fail(FString::Printf(TEXT("starship_in_%s: %d models are missing (art step starship-art): %s"), View.Name, S.Missing.Num(), *FString::Join(S.Missing, TEXT(", "))));
			}
		};
		Phases.Add(MoveTemp(Phase));
	}

	// What the bridge windows show in the air and in orbit (on the ground they show the picture taken when one goes aboard).
	const struct
	{
		const TCHAR* Name;
		EStarshipOutside What;
	} Outsides[] = {{TEXT("clouds"), EStarshipOutside::Clouds}, {TEXT("orbit"), EStarshipOutside::Orbit}, {TEXT("nothing"), EStarshipOutside::Nothing}};
	for (const auto& Each : Outsides)
	{
		FPhase Phase;
		Phase.Name = FString::Printf(TEXT("starship_window_%s"), Each.Name);
		Phase.WarmupSeconds = 5.0f;
		Phase.MeasureSeconds = 3.0f;
		const EStarshipOutside What = Each.What;
		const FString Name = Phase.Name;
		Phase.Setup = [=, this]()
		{
			UImperialDeckSubsystem* const Deck = GetWorld()->GetSubsystem<UImperialDeckSubsystem>();
			const FVector Origin = StarshipSmokeOrigin + FVector(0.0, 0.0, 90000.0);
			if (!Deck || !Deck->IsShown())
			{
				Fail(FString::Printf(TEXT("%s: the inside is not drawn"), *Name));
				return;
			}
			Deck->ShowOutside(What);
			const FVector Eye = Origin + FVector(4830.0, 2130.0, 630.0);
			ViewFrom(Eye, FRotator(-4.0, -90.0, 0.0));
			Camera->GetCameraComponent()->SetFieldOfView(84.0f);
		};
		Phase.Verify = [=, this]()
		{
			if (GetWorld()->GetSubsystem<UImperialDeckSubsystem>()->GetOutside() != What)
			{
				Fail(FString::Printf(TEXT("%s: the windows show something else"), *Name));
			}
		};
		Phases.Add(MoveTemp(Phase));
	}
}
