// Smoke test `executions` (docs/design/executions.md; sneed 2026-12-24): the main character, a longsword in hand on a flat map, puts two
// downed raiders to death: one out cold (limp, Unreal's physics) and one awake who crawls off; then the same two again with a spear, a tap and then held (both play a recorded part then). Every frame from the walk up to two
// seconds after the blow is saved at a steady 30 a second (executions/rec_sword_out_0000.png, rec_spear_crawl_0000.png ...), so that sneed can watch
// it as a film: `ffmpeg -framerate 30 -i rec_spear_out_%04d.png -pix_fmt yuv420p out.mp4`.
// Each phase waits for what the sim says has happened, never for a number of frames.
#include "SmokeTest.h"

#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include "ExecutionSubsystem.h"
#include "PawnActor.h"
#include "PawnSubsystem.h"
#include "ProtagonistSubsystem.h"
#include "SimSubsystem.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	const FVector ExecSmokeOrigin(-2150000.0, 0.0, 0.0);
	constexpr colony::FactionId kExecSmokeFoes = 77;
	constexpr int64 ExecSmokeAfterSteps = 60;  // the film goes on this long after the blow has swung out

	struct FExecSmokeState
	{
		colony::Entity Me = colony::kNoEntity;
		colony::Entity Foe = colony::kNoEntity;
		int32 Blows = 0;
		int32 Beats = 0;
		int32 Jolts = 0;
		int32 Pins = 0;
		int32 Struggles = 0;
		int32 Camera = 0;
		int32 Recorded = 0;
		int64 LastBlow = 0;
		int64 EndedAt = -1;
		bool bLies = false;     // out cold and limp, or crawling, as it should be
		bool bSent = false;
		bool bStruck = false;   // the recorded blow plays on the killer
		bool bCrawled = false;  // it was still crawling while the killer came
		bool bDead = false;
		bool bPerformed = false;  // held: awake under the foot, playing its own clip, not limp
		bool bHeldAlive = false;  // held down under the foot by physics, still alive
		bool bLimp = false;     // and Unreal's physics has the body
		bool bLostStep = false;
	};

	int32 ExecSmokePart(const colony::Sim& Sim, colony::Entity Pawn, const char* Name)
	{
		const std::vector<std::string> Labels = Sim.health().partLabels(Sim.things().registry().get<colony::Thing>(Pawn).def);
		const auto It = std::find(Labels.begin(), Labels.end(), std::string(Name));
		return It != Labels.end() ? static_cast<int32>(It - Labels.begin()) : 0;
	}

	colony::Entity ExecSmokeFoe(colony::Sim& Sim, const colony::CellPos& Cell)
	{
		const colony::Entity Pawn = Sim.things().spawn(std::string("Human"), Cell);
		if (Pawn != colony::kNoEntity)
		{
			colony::Colonist Who;
			Who.age = 30;
			Sim.things().registry().emplace_or_replace<colony::Colonist>(Pawn, Who);
			std::string Why;
			Sim.fighters().setFaction(Pawn, kExecSmokeFoes, Why);
		}
		return Pawn;
	}

	void ExecSmokeSteady(bool bOn)
	{
		FApp::SetUseFixedTimeStep(bOn);
		FApp::SetFixedDeltaTime(1.0 / 30.0);
	}
}

void USmokeTestSubsystem::BuildExecutionsPhases()
{
	MaxPhaseStep = 0.1f;
	const TSharedRef<FExecSmokeState> State = MakeShared<FExecSmokeState>();
	const bool bWasSteady = FApp::UseFixedTimeStep();
	const auto Bridge = [this]() { return GetWorld()->GetSubsystem<USimSubsystem>(); };
	const auto Exec = [this]() { return GetWorld()->GetSubsystem<UExecutionSubsystem>(); };
	const auto Actor = [this](colony::Entity Who)
	{
		const USimPawnSubsystem* Pawns = GetWorld()->GetSubsystem<USimPawnSubsystem>();
		return Pawns ? Pawns->FindPawn(Who) : nullptr;
	};

	FPhase Setup;
	Setup.Name = TEXT("exec_setup");
	Setup.WarmupSeconds = 4.0f;
	Setup.MeasureSeconds = 1.0f;
	Setup.Setup = [=, this]()
	{
		USimSubsystem* B = Bridge();
		UProtagonistSubsystem* P = GetWorld()->GetSubsystem<UProtagonistSubsystem>();
		if (!B || !P || !Exec())
		{
			Fail(TEXT("USimSubsystem, UProtagonistSubsystem or UExecutionSubsystem did not start"));
			return;
		}
		if (IConsoleVariable* Hour = IConsoleManager::Get().FindConsoleVariable(TEXT("Sky.Hour")))
		{
			Hour->Set(16.0f, ECVF_SetByCode);
		}
		FSimStartOptions Options;
		Options.Seed = 42;
		Options.MapSize = 128;
		Options.bFlatMap = true;
		Options.Scenario = TEXT("Crashlanded");
		B->SetWorldOrigin(ExecSmokeOrigin);
		if (!B->StartSim(Options))
		{
			Fail(TEXT("The game's data did not load"));
			return;
		}
		B->SetSpeed(1);
		State->Me = P->FindProtagonist();
		B->StepOnce();
		colony::Sim* Sim = const_cast<colony::Sim*>(B->GetSim());
		std::string Why;
		if (State->Me == colony::kNoEntity || !P->EnterDirectMode(State->Me))
		{
			Fail(TEXT("could not take control of the protagonist"));
		}
		else if (!Sim || !Sim->combat().equip(State->Me, Sim->things().make(Sim->defs().idOf("Things", "Melee_Longsword")), &Why))
		{
			Fail(FString::Printf(TEXT("could not take the longsword: %s"), UTF8_TO_TCHAR(Why.c_str())));
		}
	};
	Phases.Add(MoveTemp(Setup));

	for (int32 Case = 0; Case < 6; ++Case)
	{
		const bool bSpear = Case >= 2;
		const bool bCrawls = Case % 2 == 1;
		const bool bHeld = Case >= 4;
		const FString Kind = FString(bHeld ? TEXT("held_") : bSpear ? TEXT("spear_") : TEXT("sword_")) + (bCrawls ? TEXT("crawl") : TEXT("out"));

		// One raider is struck down beside the player, until it is out cold (blows to the head) or can only crawl (to the body).
		FPhase Down;
		Down.Name = TEXT("exec_down_") + Kind;
		Down.WarmupSeconds = 1.0f;
		Down.MeasureSeconds = 0.5f;
		Down.Setup = [=, this]()
		{
			USimSubsystem* B = Bridge();
			colony::Sim* Sim = B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr;
			const colony::ThingView* Me = B ? B->GetCurrentSnapshot().find(State->Me) : nullptr;
			const colony::Entity Player = State->Me;
			*State = FExecSmokeState();
			State->Me = Player;
			if (!Sim || !Me || !Exec())
			{
				Fail(TEXT("no player to do it"));
				return;
			}
			std::string Why;
			if (bSpear && !bCrawls && !Sim->combat().equip(Player, Sim->things().make(Sim->defs().idOf("Things", "Melee_Spear")), &Why))
			{
				Fail(FString::Printf(TEXT("could not take the spear: %s"), UTF8_TO_TCHAR(Why.c_str())));
				return;
			}
			const colony::CellPos Here{FMath::FloorToInt32(Me->x), FMath::FloorToInt32(Me->y), Me->level};
			State->Foe = ExecSmokeFoe(*Sim, colony::CellPos{Here.x + (bCrawls ? 0 : 1), Here.y + (bCrawls ? 1 : 0), Here.level});
			State->Beats = Exec()->GetBeats();
			State->Jolts = Exec()->GetJolts();
			State->Pins = Exec()->GetPins();
			State->Struggles = Exec()->GetStruggles();
			State->Camera = Exec()->GetCameraFrames();
		};
		Down.OnFrame = [=]()
		{
			USimSubsystem* B = Bridge();
			colony::Sim* Sim = B ? const_cast<colony::Sim*>(B->GetSim()) : nullptr;
			const colony::ThingView* Foe = B ? B->GetCurrentSnapshot().find(State->Foe) : nullptr;
			const ASimPawnActor* Body = Actor(State->Foe);
			if (!Sim || !Foe || !Body)
			{
				return;
			}
			State->bLies = Foe->downed && !Foe->dead && (bCrawls ? Foe->crawling && !Body->IsRagdoll() : !Foe->crawling && Body->IsRagdollAsleep());
			if (!Foe->dead && !(Foe->downed && Foe->crawling == bCrawls) && State->Blows < 40 && B->GetSteps() - State->LastBlow >= 6)
			{
				State->LastBlow = B->GetSteps();
				Sim->things().registry().emplace_or_replace<colony::Stunned>(State->Foe, colony::Stunned{12});  // it stays where it is meanwhile
				++State->Blows;
				colony::Rng Dice(static_cast<uint64>(State->Blows));
				Sim->health().applyDamage(State->Foe, Sim->health().damageTypeId("Blunt"), bCrawls ? 12.0f : 2.0f, ExecSmokePart(*Sim, State->Foe, bCrawls ? "torso" : "head"), Dice);
			}
		};
		Down.Ready = [=]() { return State->bLies; };
		Down.Verify = [=, this]()
		{
			PhaseNumbers.Add(TEXT("blows"), State->Blows);
			if (!State->bLies)
			{
				Fail(FString::Printf(TEXT("the raider never lay there %s"), bCrawls ? TEXT("crawling") : TEXT("out cold and limp")));
			}
		};
		Phases.Add(MoveTemp(Down));

		// The order, the walk to the spot, the blow, and what the body does then: all of it saved as pictures.
		FPhase Walk;
		Walk.Name = TEXT("exec_walk_") + Kind;
		Walk.WarmupSeconds = 0.1f;
		Walk.MeasureSeconds = 0.05f;
		const auto Watch = [=, this]()
		{
			USimSubsystem* B = Bridge();
			const colony::ThingView* Me = B ? B->GetCurrentSnapshot().find(State->Me) : nullptr;
			const colony::ThingView* Foe = B ? B->GetCurrentSnapshot().find(State->Foe) : nullptr;
			if (!Me || !Exec())
			{
				return;
			}
			if (!State->bSent && Me->executable == State->Foe)
			{
				State->bSent = true;
				colony::ExecuteCommand Order;
				Order.pawn = State->Me;
				Order.target = State->Foe;
				Order.mode = bHeld ? colony::ExecuteMode::Long : colony::ExecuteMode::Quick;
				B->Submit(Order);
				return;
			}
			const ASimPawnActor* Body = Actor(State->Foe);
			const bool bAtIt = Me->executing != colony::kNoEntity;
			State->bStruck = State->bStruck || (bAtIt && Me->motionClip.valid());
			State->bCrawled = State->bCrawled || (bAtIt && Foe && Foe->crawling && !Foe->dead && Body && !Body->IsRagdoll());
			State->bDead = State->bDead || (Foe && Foe->dead);
			State->bHeldAlive = State->bHeldAlive || (bAtIt && Exec()->GetPins() > State->Pins && Foe && !Foe->dead && Body && Body->IsRagdoll());
			State->bPerformed = State->bPerformed || (bAtIt && Exec()->GetPins() > State->Pins && Foe && !Foe->dead && Foe->motionClip.valid() && Body && !Body->IsRagdoll() && Body->IsInMotionClip());
			State->bLimp = State->bLimp || (State->bDead && Body && Body->IsRagdoll());
			State->bLostStep = State->bLostStep || (State->bSent && !State->bStruck && State->EndedAt < 0 && Foe && Foe->dead);
			if (State->bStruck && !bAtIt && State->EndedAt < 0)
			{
				State->EndedAt = B->GetSteps();
			}
			if (State->bSent)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke/executions") / FString::Printf(TEXT("rec_%s_%04d.png"), *Kind, State->Recorded++), false, false);
			}
		};
		Walk.Setup = []() { ExecSmokeSteady(true); };
		Walk.OnFrame = Watch;
		Walk.Ready = [=]() { return State->bStruck; };
		Walk.Verify = [=, this]()
		{
			if (!State->bSent || !State->bStruck)
			{
				Fail(State->bSent ? TEXT("the killer never came to the blow") : TEXT("the downed raider was never offered"));
			}
			if (bCrawls && !State->bCrawled)
			{
				Fail(TEXT("the raider stopped crawling when the killer came"));
			}
		};
		Phases.Add(MoveTemp(Walk));

		FPhase Blow;
		Blow.Name = TEXT("exec_blow_") + Kind;
		Blow.WarmupSeconds = 0.1f;
		Blow.MeasureSeconds = 0.05f;
		Blow.OnFrame = Watch;
		Blow.Ready = [=]() { return State->EndedAt >= 0 && Bridge() && Bridge()->GetSteps() - State->EndedAt >= ExecSmokeAfterSteps; };
		Blow.Verify = [=, this]()
		{
			ExecSmokeSteady(bWasSteady);
			if (!Exec())
			{
				return;
			}
			PhaseNumbers.Add(TEXT("pictures"), State->Recorded);
			PhaseNumbers.Add(TEXT("missCm"), Exec()->GetMissCm());
			PhaseNumbers.Add(TEXT("jolts"), Exec()->GetJolts() - State->Jolts);
			PhaseNumbers.Add(TEXT("struggles"), Exec()->GetStruggles() - State->Struggles);
			PhaseNumbers.Add(TEXT("cameraFrames"), Exec()->GetCameraFrames() - State->Camera);
			if (State->EndedAt < 0 || !State->bDead || State->bLostStep)
			{
				Fail(FString::Printf(TEXT("%s: ended %d, dead %d, dead before the blow %d"), *Kind, State->EndedAt >= 0 ? 1 : 0, State->bDead ? 1 : 0, State->bLostStep ? 1 : 0));
			}
			else if (bHeld && (!State->bPerformed || State->bHeldAlive))
			{
				Fail(FString::Printf(TEXT("%s: played its part %d, went limp alive %d"), *Kind, State->bPerformed ? 1 : 0, State->bHeldAlive ? 1 : 0));
			}
			else if (bSpear && !bHeld && (!State->bHeldAlive || (bCrawls && Exec()->GetStruggles() == State->Struggles)))
			{
				Fail(FString::Printf(TEXT("%s: held down alive %d, struggled %d times"), *Kind, State->bHeldAlive ? 1 : 0, Exec()->GetStruggles() - State->Struggles));
			}
			else if (!State->bLimp || (!bSpear && Exec()->GetJolts() == State->Jolts))
			{
				Fail(FString::Printf(TEXT("%s: the body went limp %d, felt the blade %d times"), *Kind, State->bLimp ? 1 : 0, Exec()->GetJolts() - State->Jolts));
			}
			else if (Exec()->GetMissCm() < 0.0f || Exec()->GetMissCm() > (bSpear ? 30.0f : 20.0f))
			{
				Fail(FString::Printf(TEXT("%s: the weapon landed %.0f cm from where it should on the drawn body"), *Kind, Exec()->GetMissCm()));
			}
			else if (Exec()->GetCameraFrames() == State->Camera)
			{
				Fail(FString::Printf(TEXT("%s: the camera never looked"), *Kind));
			}
		};
		Phases.Add(MoveTemp(Blow));
	}
}
