// Smoke test `landers` (docs/design/concord-shuttle.md): an envoy and a trader of the Concord each come in their own shuttle, then its
// troops come down in landers, the ramps drop and they storm out; a lander fires its nose gun, and is shot to a wreck. It steps the sim itself, so no frame rate matters.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"

#include "OverseerPawn.h"
#include "OverseerSubsystem.h"
#include "ShuttleSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

namespace
{
	const FVector LandersSmokeOrigin(-3400000.0, 1800000.0, 0.0);

	/** Steps until the newest shuttle is in `Phase` and at least `Progress` through it. */
	bool LandersStepTo(USimSubsystem& Bridge, int32 Phase, float Progress, int32 MostSteps)
	{
		for (int32 I = 0; I < MostSteps; ++I)
		{
			const colony::Snapshot& Snapshot = Bridge.GetCurrentSnapshot();
			if (!Snapshot.shuttles.empty() && Snapshot.shuttles.back().phase == Phase && Snapshot.shuttles.back().progress >= Progress)
			{
				return true;
			}
			Bridge.StepOnce();
		}
		return false;
	}
}

void USmokeTestSubsystem::BuildLandersPhases()
{
	MaxPhaseStep = 0.1f;  // a frozen frame must not use up a short phase
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Shuttle = [this]() { return GetWorld()->GetSubsystem<UShuttleSubsystem>(); };
	const auto Overseer = [this]() { return GetWorld()->GetSubsystem<UOverseerSubsystem>(); };
	const auto AddPhase = [this](const TCHAR* Name, TFunction<void()> Setup, TFunction<void()> Check)
	{
		FPhase Phase;
		Phase.Name = Name;
		Phase.Setup = MoveTemp(Setup);
		Phase.WarmupSeconds = 2.0f;
		Phase.MeasureSeconds = 0.5f;
		Phase.Verify = MoveTemp(Check);
		Phases.Add(MoveTemp(Phase));
	};
	const auto Aim = [=](float Zoom)
	{
		const colony::Snapshot& Snapshot = Bridge()->GetCurrentSnapshot();
		AOverseerPawn* const Pawn = Overseer()->GetOverseerPawn();
		if (Pawn && !Snapshot.shuttles.empty())
		{
			Pawn->ResetView();
			Pawn->Zoom(Zoom);
			Pawn->FocusOn(Bridge()->SimToWorld(Snapshot.shuttles.back().x, Snapshot.shuttles.back().y, 0));
			Pawn->SnapCamera();
		}
	};
	// The pieces of the newest shuttle are all there and its pose is what the phase asks.
	const auto CheckCraft = [=, this](const TCHAR* Name, const char* Craft, bool bDown)
	{
		const colony::Snapshot& Snapshot = Bridge()->GetCurrentSnapshot();
		if (Snapshot.shuttles.empty())
		{
			Fail(FString::Printf(TEXT("%s: no shuttle came"), Name));
			return;
		}
		const colony::ShuttleView& View = Snapshot.shuttles.back();
		int32 Missing = 0;
		const int32 Drawn = Shuttle()->GetCraftPieces(View.id, Missing);
		if (View.craft != Craft || Drawn == 0 || Missing > 0)
		{
			Fail(FString::Printf(TEXT("%s: %s, %d pieces drawn, %d missing"), Name, UTF8_TO_TCHAR(View.craft.c_str()), Drawn, Missing));
		}
		FShuttlePose Pose;
		if (!Shuttle()->GetPose(View.id, Pose))
		{
			Fail(FString::Printf(TEXT("%s: it is not drawn"), Name));
		}
		else if (bDown ? (Pose.UpM > 0.01f || Pose.Door < 0.99f || Pose.Gear < 0.99f) : (Pose.UpM < 1.0f || Shuttle()->GetFlamesDrawn() < 6))
		{
			Fail(FString::Printf(TEXT("%s: up %.1f m, ramp %.2f, gear %.2f, %d flames"), Name, Pose.UpM, Pose.Door, Pose.Gear, Shuttle()->GetFlamesDrawn()));
		}
		Notes.Add(FString::Printf(TEXT("%s: %d pieces, up %.1f m, ramp %.2f, %d aboard"), Name, Drawn, Pose.UpM, Pose.Door, View.aboard));
	};
	const auto Send = [=, this](const colony::Command& Order, int32 Phase, float Progress, const TCHAR* Name)
	{
		const size_t Before = Bridge()->GetCurrentSnapshot().shuttles.size();
		Bridge()->Submit(Order);
		for (int32 I = 0; I < 5; ++I)
		{
			Bridge()->StepOnce();
		}
		if (Bridge()->GetCurrentSnapshot().shuttles.size() <= Before || !LandersStepTo(*Bridge(), Phase, Progress, 900))
		{
			Fail(FString::Printf(TEXT("%s: no shuttle got that far"), Name));
		}
	};

	AddPhase(TEXT("landers_envoy"), [=, this]()
	{
		USimSubsystem* const B = Bridge();
		if (!B || !Shuttle() || !Overseer())
		{
			Fail(TEXT("USimSubsystem, UShuttleSubsystem or UOverseerSubsystem did not start"));
			return;
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 192;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(LandersSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(0);
		// The flat map is full of trees, and a lander sets down only where nothing taller than grass stands.
		colony::Sim* const Sim = const_cast<colony::Sim*>(B->GetColonySim());
		for (int32 Y = 0; Y < Options.MapSize; ++Y)
		{
			for (int32 X = 0; X < Options.MapSize; ++X)
			{
				const colony::CellPos Cell{X, Y, 0};
				if (Sim->plants().has(Cell) && Sim->defs().get(Sim->plants().defAt(Cell)).defName() != "Plant_Grass")
				{
					Sim->plants().remove(Cell);
				}
			}
		}
		if (IConsoleVariable* const Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(12.0f, ECVF_SetByCode);
		}
		if (!Overseer()->EnterOverseerMode())
		{
			Fail(TEXT("The overseer camera did not start"));
			return;
		}
		Bridge()->Submit(colony::AdjustGoodwillCommand{"Concord", 200.0f});
		Send(colony::StartVisitCommand{"Concord", "Visitors", "", colony::kShuttleEdge}, 1, 0.0f, TEXT("landers_envoy"));
		Aim(2.0f);
	}, [=]() { CheckCraft(TEXT("landers_envoy"), "Shuttle_ConcordEnvoy", true); });

	AddPhase(TEXT("landers_trader"), [=]()
	{
		Send(colony::StartVisitCommand{"Concord", "Caravan", "", colony::kShuttleEdge}, 1, 0.0f, TEXT("landers_trader"));
		Aim(2.0f);
	}, [=]() { CheckCraft(TEXT("landers_trader"), "Shuttle_ConcordCargo", true); });

	AddPhase(TEXT("landers_air"), [=]()
	{
		// Friends until here, for the envoy and the trader. A lander's gun fires only at enemies.
		Bridge()->Submit(colony::AdjustGoodwillCommand{"Concord", -200.0f});
		Bridge()->StepOnce();
		Send(colony::StartRaidCommand{"Concord", 1500.0f, colony::kRaidByLander}, 0, 0.7f, TEXT("landers_air"));
		Aim(3.0f);
	}, [=]() { CheckCraft(TEXT("landers_air"), "Shuttle_ConcordLander", false); });

	AddPhase(TEXT("landers_down"), [=, this]()
	{
		if (!LandersStepTo(*Bridge(), 1, 0.0f, 900))
		{
			Fail(TEXT("landers_down: it never landed"));
		}
		for (int32 I = 0; I < 90; ++I)
		{
			Bridge()->StepOnce();
		}
		Aim(2.0f);
	}, [=, this]()
	{
		CheckCraft(TEXT("landers_down"), "Shuttle_ConcordLander", true);
		int32 Out = 0;
		for (const colony::Squad& Squad : Bridge()->GetColonySim()->raids().state().squads)
		{
			Out += static_cast<int32>(Squad.members.size());
		}
		if (Out == 0)
		{
			Fail(TEXT("landers_down: nobody stepped out"));
		}
	});

	// A colonist 16 m in front of a lander's nose: the gun turns to them and fires.
	AddPhase(TEXT("landers_gun"), [=, this]()
	{
		USimSubsystem* const B = Bridge();
		const colony::ShuttleView View = B->GetCurrentSnapshot().shuttles.back();
		colony::Sim* const Sim = const_cast<colony::Sim*>(B->GetColonySim());
		const int32 AheadX = View.rot == 1 ? 1 : View.rot == 3 ? -1 : 0;
		const int32 AheadY = View.rot == 0 ? 1 : View.rot == 2 ? -1 : 0;
		const colony::CellPos Cell{FMath::FloorToInt32(View.x) + AheadX * 24 + AheadY * 4, FMath::FloorToInt32(View.y) + AheadY * 24 - AheadX * 4, 0};
		if (View.phase != 1 || !Sim->map().inBounds(Cell))
		{
			Fail(TEXT("landers_gun: no lander stands with room in front of it"));
			return;
		}
		Sim->jobs().addWorker(Sim->things().spawn("Human", Cell));
		const TSharedRef<int32> Shots = MakeShared<int32>(0);
		const FDelegateHandle Heard = B->OnSimEvent.AddLambda([Shots, Craft = View.building](const colony::Event& Event)
		{
			*Shots += Event.type == colony::EventType::ShotFired && Event.thing == Craft ? 1 : 0;
		});
		for (int32 I = 0; I < 200 && *Shots < 3; ++I)
		{
			B->StepOnce();
		}
		B->OnSimEvent.Remove(Heard);
		if (*Shots < 3)
		{
			Fail(FString::Printf(TEXT("landers_gun: %d shots in 200 steps"), *Shots));
		}
		Notes.Add(FString::Printf(TEXT("landers_gun: %d shots"), *Shots));
		Aim(2.0f);
	}, [=, this]()
	{
		const colony::Snapshot& Snapshot = Bridge()->GetCurrentSnapshot();
		if (Snapshot.shuttles.empty() || FMath::Abs(Shuttle()->GetGunYaw(Snapshot.shuttles.back().id)) < 2.0f)
		{
			Fail(TEXT("landers_gun: the drawn gun never turned to its target"));
		}
	});

	// Shot to pieces where it stands: a blast, and a burnt-out wreck of all its pieces.
	AddPhase(TEXT("landers_wreck"), [=, this]()
	{
		USimSubsystem* const B = Bridge();
		const colony::ShuttleView View = B->GetCurrentSnapshot().shuttles.back();
		const_cast<colony::Sim*>(B->GetColonySim())->things().destroy(View.building);
		B->StepOnce();
		B->StepOnce();
		if (!LandersStepTo(*B, 4, 0.0f, 120))
		{
			Fail(TEXT("landers_wreck: it left no wreck"));
		}
		Aim(2.0f);
	}, [=, this]()
	{
		const colony::Snapshot& Snapshot = Bridge()->GetCurrentSnapshot();
		int32 Missing = 0;
		if (Snapshot.shuttles.empty() || Snapshot.shuttles.back().phase != 4 || !Shuttle()->IsWreck(Snapshot.shuttles.back().id) ||
			Shuttle()->GetCraftPieces(Snapshot.shuttles.back().id, Missing) == 0)
		{
			Fail(TEXT("landers_wreck: the wreck is not drawn"));
		}
	});
}
